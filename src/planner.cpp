#include "planner.hpp"

#include <algorithm>
#include <array>
#include <string_view>
#include <cctype>
#include <set>
#include <vector>

#include "idle.hpp"
#include "paths.hpp"
#include "rule_engine.hpp"
#include "text.hpp"

namespace foldaway {
namespace {

// Names that are never planned, whatever the Rules say: files Finder keeps in every folder (moving ".localized"
// would change Finder's name for Downloads). The one place for such names; unfinished-download names go beside it.
constexpr std::array<std::string_view, 3> kExcludedNames{".DS_Store", ".localized", "Icon\r"};

bool is_excluded_name(const std::string& name) {
  return std::find(kExcludedNames.begin(), kExcludedNames.end(), name) != kExcludedNames.end();
}

bool ends_with_ignoring_case(const std::string& text, std::string_view suffix) {
  if (text.size() < suffix.size()) return false;
  return std::equal(suffix.begin(), suffix.end(), text.end() - static_cast<std::ptrdiff_t>(suffix.size()),
                    [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) ==
                                                std::tolower(static_cast<unsigned char>(b)); });
}

// Names browsers give a download that is not finished yet. Adding a browser is a one-line change here.
//  - File name endings, compared without letter case: Chrome ".crdownload", Firefox ".part", and the common
//    ".partial" and ".tmp", and Safari's ".download", which is usually a folder (so it is also checked for folders).
//    Only general knowledge; none was seen in the prototype.
//  - A hidden ".com.<vendor>.<Browser>.<random>" file, as Brave writes (observed as ".com.brave.Browser.XXXXXX",
//    already at full size before it is renamed to the final name). Chrome likely does the same (unverified).
// The quarantine attribute is deliberately not used as a "finished" signal: its change on completion was seen once
// and is a guess (ADR 0006). The idle time covers anything this list misses.
constexpr std::array<std::string_view, 5> kUnfinishedFileEndings{".crdownload", ".download", ".part", ".partial",
                                                                  ".tmp"};
constexpr std::string_view kUnfinishedFolderEnding = ".download";
constexpr std::string_view kUnfinishedHiddenPrefix = ".com.";  // then <vendor>.<Browser>.<random>

bool starts_with_ignoring_case(std::string_view text, std::string_view prefix) {
  return text.size() >= prefix.size() &&
         std::equal(prefix.begin(), prefix.end(), text.begin(), [](char a, char b) {
           return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
         });
}

bool is_hidden_browser_temp_name(const std::string& name) {
  if (!starts_with_ignoring_case(name, kUnfinishedHiddenPrefix)) return false;
  // ".com.brave.Browser.k2Lm9P": the vendor, the browser and the random part are each non-empty.
  const std::string_view rest = std::string_view(name).substr(kUnfinishedHiddenPrefix.size());
  const auto vendor_end = rest.find('.');
  if (vendor_end == std::string_view::npos || vendor_end == 0) return false;
  const auto browser_end = rest.find('.', vendor_end + 1);
  if (browser_end == std::string_view::npos || browser_end == vendor_end + 1) return false;
  return browser_end + 1 < rest.size();
}

// A download that is not finished, judged by name alone: a file with a temporary download name, or Safari's
// "name.download" folder. Any other folder or link keeps its real Skip reason, wrong kind of item.
bool is_unfinished_download(const FolderEntry& entry) {
  if (entry.kind == EntryKind::directory) return ends_with_ignoring_case(entry.name, kUnfinishedFolderEnding);
  if (entry.kind != EntryKind::regular_file) return false;
  for (std::string_view ending : kUnfinishedFileEndings) {
    if (ends_with_ignoring_case(entry.name, ending)) return true;
  }
  return is_hidden_browser_temp_name(entry.name);
}

// Plain words for an item that is not a plain file.
std::string kind_of(const FolderEntry& entry) {
  switch (entry.kind) {
    case EntryKind::directory: return ends_with_ignoring_case(entry.name, ".app") ? "app bundle" : "folder";
    case EntryKind::symbolic_link: return "symbolic link";
    case EntryKind::regular_file: return "file";
    case EntryKind::other: return "not a plain file";
  }
  return "not a plain file";
}

// A path's names from the top, folded as a Mac disk compares them, without "." parts or a trailing "/".
std::vector<std::string> folded_parts(const std::filesystem::path& path) {
  std::vector<std::string> parts;
  for (const std::filesystem::path& part : path.lexically_normal()) {
    if (!part.empty()) parts.push_back(fold_name(part.string()));
  }
  return parts;
}

bool starts_with_parts(const std::vector<std::string>& parts, std::size_t from, const std::vector<std::string>& prefix) {
  if (parts.size() - from < prefix.size()) return false;
  return std::equal(prefix.begin(), prefix.end(), parts.begin() + static_cast<std::ptrdiff_t>(from));
}

}  // namespace

bool at_or_below(const Filesystem& filesystem, const std::filesystem::path& path,
                 const std::filesystem::path& folder) {
  // By spelling as written, then by spelling once every link in either path is followed, so a link to the folder,
  // to a folder inside it, or to a folder above it is caught wherever it sits.
  if (starts_with_parts(folded_parts(path), 0, folded_parts(folder))) return true;
  if (starts_with_parts(folded_parts(filesystem.resolved_path(path)), 0,
                        folded_parts(filesystem.resolved_path(folder)))) {
    return true;
  }
  // Then by identity, for a second spelling that is not a link, such as macOS's firmlink
  // "/System/Volumes/Data/Users/..." for "/Users/...": folder is named by its nearest existing folder (disk and
  // inode) and the names below it that do not exist yet, and path is at or below it when some existing folder at or
  // above path is that same folder, with those names next below it.
  std::vector<std::string> folder_missing;  // folded, nearest the anchor first
  std::filesystem::path anchor = folder.lexically_normal();
  std::optional<FolderIdentity> anchor_id;
  while (true) {
    if (anchor.has_filename() || !anchor.has_relative_path()) {
      anchor_id = filesystem.folder_identity(anchor);
      if (anchor_id || !anchor.has_relative_path()) break;
      folder_missing.insert(folder_missing.begin(), fold_name(anchor.filename().string()));
    }
    anchor = anchor.parent_path();  // also drops a trailing "/"
  }
  if (!anchor_id) return false;
  const std::vector<std::string> path_parts = folded_parts(path);
  // Every existing folder at or above path, from path up, compared with the anchor.
  std::filesystem::path above = path.lexically_normal();
  std::size_t below_count = 0;  // how many of path's names lie below `above`
  while (true) {
    if (above.has_filename() || !above.has_relative_path()) {
      if (filesystem.folder_identity(above) == anchor_id &&
          starts_with_parts(path_parts, path_parts.size() - below_count, folder_missing)) {
        return true;
      }
      if (!above.has_relative_path()) break;
      ++below_count;
    }
    above = above.parent_path();
  }
  return false;
}

// As in the RuleEngine, a leading dot starts a hidden name and a trailing dot ends one, so neither is an extension.
std::string with_counter(const std::string& name, int counter) {
  const std::string mark = " (" + std::to_string(counter) + ")";
  const auto dot = name.rfind('.');
  if (dot == std::string::npos || dot == 0 || dot + 1 == name.size()) return name + mark;
  return name.substr(0, dot) + mark + name.substr(dot);
}

std::string Planner::claim_folder_key(const std::filesystem::path& folder) const {
  // The folder is named by the identity of its nearest existing folder plus the parts below it that do not exist
  // yet, so two spellings of one folder (or a symbolic link to it or to a parent) share names. Letter case and
  // accent spelling are folded with the name, the cautious choice because most Mac disks treat those names as the
  // same (on a case-sensitive disk this can add a counter that was not needed, never lose a file).
  std::filesystem::path tidied = folder.lexically_normal();
  if (!tidied.has_filename() && tidied.has_relative_path()) tidied = tidied.parent_path();  // drop a trailing "/"
  std::filesystem::path at = tidied;
  std::string below;
  while (true) {
    if (const auto id = filesystem_.folder_identity(at)) {
      return std::to_string(id->disk) + ":" + std::to_string(id->inode) + below;
    }
    if (!at.has_relative_path()) return tidied.string();
    below = "/" + at.filename().string() + below;
    at = at.parent_path();
  }
}

std::optional<std::filesystem::path> Planner::free_name(const std::filesystem::path& folder,
                                                        const std::string& folder_key, const std::string& name,
                                                        std::set<std::string>& claimed) const {
  // A prediction only: the real move (ticket 06) finds the name again by refusing to overwrite. Bounded like the
  // Mover's search, so a folder where every name counts as taken (none can be looked at) cannot loop forever.
  for (int counter = 1; counter <= kMaxCounter; ++counter) {
    const std::string candidate = counter == 1 ? name : with_counter(name, counter);
    if (filesystem_.exists(folder / candidate)) continue;
    if (claimed.insert(fold_name(folder_key + "/" + candidate)).second) return folder / candidate;
  }
  return std::nullopt;
}

bool Planner::check_idle(Decision& decision, const Rule& rule, const RulesFile& rules,
                         std::chrono::system_clock::time_point now) const {
  const std::optional<FileDates> dates = filesystem_.file_dates(decision.source);
  if (!dates) {
    decision.skip = SkipReason::unreadable_file;
    return false;
  }
  if (backlog_cutoff_ && in_backlog(*dates, idle_hours_for(rule, rules), *backlog_cutoff_)) {
    // No detail: a Receipt would repeat it after every example name. `status` says how to change the choice.
    decision.skip = SkipReason::backlog;
    return false;
  }
  IdleVerdict verdict = idle_verdict(*dates, idle_hours_for(rule, rules), now);
  switch (verdict.state) {
    case IdleState::idle: return true;
    case IdleState::waiting: decision.skip = SkipReason::not_idle_yet; break;
    case IdleState::date_in_future: decision.skip = SkipReason::date_in_future; break;
  }
  decision.detail = std::move(verdict.detail);
  return false;
}

const char* describe(SkipReason reason) {
  switch (reason) {
    case SkipReason::no_matching_rule: return "no matching rule";
    case SkipReason::wrong_kind_of_item: return "wrong kind of item";
    case SkipReason::different_disk: return "different disk";
    case SkipReason::already_in_destination: return "already in its destination folder";
    case SkipReason::destination_not_a_folder: return "destination is not a folder";
    case SkipReason::excluded: return "excluded";
    case SkipReason::still_downloading: return "still downloading";
    case SkipReason::not_idle_yet: return "not idle yet";
    case SkipReason::unreadable_file: return "file cannot be read";
    case SkipReason::date_in_future: return "date is in the future";
    case SkipReason::folder_changed: return "folder changed since planning";
    case SkipReason::name_collision_unresolved: return "name collision unresolved";
    case SkipReason::move_failed: return "move failed";
    case SkipReason::destination_reserved: return "destination is foldaway's own data folder";
    case SkipReason::destination_unchecked: return "destination cannot be checked";
    case SkipReason::destination_is_source: return "destination is a Source folder";
    case SkipReason::needs_review: return "needs review";
    case SkipReason::backlog: return "in the Backlog";
  }
  return "unknown";
}

Planner::ExistingFolder Planner::nearest_existing_folder(const std::filesystem::path& path) const {
  std::filesystem::path at = path.lexically_normal();
  if (!at.has_filename() && at.has_relative_path()) at = at.parent_path();  // drop a trailing "/"
  while (true) {
    if (auto id = filesystem_.folder_identity(at)) return {at, id};
    if (!at.has_relative_path()) return {at, std::nullopt};
    at = at.parent_path();
  }
}

namespace {
// What a held path is remembered under: its names folded as a Mac disk compares them, joined.
std::string held_key(const std::filesystem::path& path) {
  std::string key;
  for (const std::string& part : folded_parts(path)) key += part + "/";
  return key;
}
}  // namespace

void Planner::hold_for_review(const std::filesystem::path& path, std::string detail) {
  held_.try_emplace(held_key(path), std::move(detail));
}

bool Planner::still_settled(const Decision& decision) const {
  return decision.moves() && decision.seen.settled_as &&
         filesystem_.file_state(decision.source) == decision.seen.settled_as;
}

std::optional<PlannedMove> Planner::intent(const Decision& decision) {
  return intent_with(decision, decision.seen.idle_hours);
}

std::optional<PlannedMove> Planner::intent(const Decision& decision, const RulesFile& rules) {
  if (!decision.seen.rule) return std::nullopt;
  return intent_with(decision, idle_hours_for(*decision.seen.rule, rules));
}

std::optional<PlannedMove> Planner::intent_with(const Decision& decision, std::int64_t idle_hours) {
  // A Decision that moves always has these from the Planner; one without them is left out rather than guessed at.
  if (!decision.moves() || !decision.seen.rule || !decision.seen.settled_as) return std::nullopt;
  return PlannedMove{decision.source, decision.destination, decision.rule_name,
                     frozen_rule(*decision.seen.rule, idle_hours), *decision.seen.settled_as, std::nullopt,
                     std::nullopt, std::nullopt};
}

std::optional<SkipReason> Planner::recheck(const Decision& decision, const SourceFolders& source_folders,
                                           const std::set<FolderIdentity>& made_this_run, RecheckDepth depth,
                                           std::string& detail) const {
  return recheck_with(decision, decision.seen.idle_hours, source_folders, made_this_run, depth, detail);
}

std::optional<SkipReason> Planner::recheck(const Decision& decision, const RulesFile& rules,
                                           const SourceFolders& source_folders,
                                           const std::set<FolderIdentity>& made_this_run, RecheckDepth depth,
                                           std::string& detail) const {
  const std::int64_t idle_hours = decision.seen.rule ? idle_hours_for(*decision.seen.rule, rules) : 0;
  return recheck_with(decision, idle_hours, source_folders, made_this_run, depth, detail);
}

std::optional<SkipReason> Planner::recheck_with(const Decision& decision, std::int64_t idle_hours,
                                                const SourceFolders& source_folders,
                                                const std::set<FolderIdentity>& made_this_run, RecheckDepth depth,
                                                std::string& detail) const {
  // The Source folder: a folder swapped in under the same name holds other files, whatever their names.
  if (const auto now = filesystem_.folder_identity(decision.source_folder); now != decision.seen.source_folder_seen) {
    detail = now ? "the Source folder" : "the Source folder is gone";
    return SkipReason::folder_changed;
  }
  // The file itself: still there, with the size, modified time and identity the readiness check saw. Asked first for
  // the plainest reason (a changed file is also no longer idle), and again last, just before the rename.
  if (!filesystem_.file_state(decision.source)) {
    detail = "gone or unreadable";
    return SkipReason::unreadable_file;
  }
  if (!still_settled(decision)) {
    detail = "changed since it was checked";
    return SkipReason::still_downloading;
  }
  // Still idle, with its dates read again (it may have been opened since) and counted to now, the time of this
  // check. Skipped between "name (N)" attempts, as reading the last-opened date asks Spotlight, which is slow, and a
  // few milliseconds cannot make a file not idle unless it is touched, which the settled check below sees.
  if (depth == RecheckDepth::full) {
    const std::optional<FileDates> dates = filesystem_.file_dates(decision.source);
    if (!dates) {
      detail = "gone or unreadable";
      return SkipReason::unreadable_file;
    }
    IdleVerdict verdict = idle_verdict(*dates, idle_hours, clock_.now());
    if (verdict.state != IdleState::idle) {
      detail = std::move(verdict.detail);
      return verdict.state == IdleState::waiting ? SkipReason::not_idle_yet : SkipReason::date_in_future;
    }
  }
  // The destination: the Plan's own checks again, then the folder itself.
  const std::filesystem::path folder = decision.destination.parent_path();
  if (const auto problem = destination_problem(decision.seen.source_folder_seen,
                                               filesystem_.disk_of(decision.source_folder), folder, source_folders,
                                               detail)) {
    return problem;
  }
  // The nearest folder that exists at or above the destination must be the one the Plan saw (so a replaced
  // "~/Sorted" is noticed even while "~/Sorted/PDFs" does not exist yet), unless this Run made it.
  const ExistingFolder now = nearest_existing_folder(folder);
  const bool same =
      (now.path == decision.seen.destination_anchor && now.identity == decision.seen.destination_anchor_seen) ||
      (now.identity && made_this_run.contains(*now.identity));
  if (!same) {
    detail = "the destination folder";
    return SkipReason::folder_changed;
  }
  // Last, so nothing slow comes between it and the rename: the file still has the size, modified time and identity
  // the readiness check saw, which the intent record holds.
  if (!still_settled(decision)) {
    detail = "changed since it was checked";
    return SkipReason::still_downloading;
  }
  return std::nullopt;
}

std::optional<SkipReason> Planner::fix_folder_problem(const Filesystem& filesystem, const Clock& clock,
                                                      const std::filesystem::path& home, const RulesFile& rules,
                                                      const std::filesystem::path& file,
                                                      const std::filesystem::path& folder, std::string& detail) {
  Planner planner(filesystem, clock);
  planner.reserve_folder(data_folder(home));
  // Read in this order: the file's folder (identity, then disk), then each Source folder.
  const std::filesystem::path from = file.parent_path();
  const std::optional<FolderIdentity> source_id = filesystem.folder_identity(from);
  const std::optional<std::uint64_t> source_disk = filesystem.disk_of(from);
  // Every Source folder by identity where it exists, and by path whether it exists or not (unlike the Plan, which
  // keeps a path only for a Source folder that does not exist).
  SourceFolders sources;
  for (const std::filesystem::path& source : rules.sources) {
    if (const auto id = filesystem.folder_identity(source)) sources.identities.insert(*id);
    sources.paths.push_back(source);
  }
  return planner.destination_problem(source_id, source_disk, folder, sources, detail);
}

Plan Planner::plan(const RulesFile& rules, PlanDepth depth) const {
  Plan plan;
  plan.planned_at = clock_.now();
  std::set<std::string> claimed;        // destinations already given to earlier files in this Plan
  // Source folders already listed, so one named twice is listed (or reported) once: by identity when it is a
  // folder, otherwise by its tidied path.
  std::set<FolderIdentity> scanned;
  std::set<std::string> scanned_paths;
  std::vector<Candidate> candidates;  // files that would move once they pass the readiness check
  for (const std::filesystem::path& folder : rules.sources) {
    if (const auto id = filesystem_.folder_identity(folder)) {
      plan.source_folders.identities.insert(*id);
    } else {
      plan.source_folders.paths.push_back(folder);
    }
  }
  DestinationCache destinations;  // this first look's answers about each destination
  for (const std::filesystem::path& folder : rules.sources) {
    const std::optional<FolderIdentity> source_id = filesystem_.folder_identity(folder);
    if (source_id && !scanned.insert(*source_id).second) continue;
    std::filesystem::path tidied = folder.lexically_normal();
    if (!tidied.has_filename() && tidied.has_relative_path()) tidied = tidied.parent_path();
    if (!source_id && !scanned_paths.insert(tidied.string()).second) continue;
    FolderListing listing = filesystem_.list_folder(folder);
    if (listing.error) {
      plan.problems.push_back({folder, listing.error});
      continue;
    }
    plan.folders_read.push_back(folder);
    const std::optional<std::uint64_t> source_disk = filesystem_.disk_of(folder);
    std::sort(listing.entries.begin(), listing.entries.end(),
              [](const FolderEntry& a, const FolderEntry& b) { return a.name < b.name; });
    for (const FolderEntry& entry : listing.entries) {
      Decision decision;
      decision.source_folder = folder;
      decision.source = folder / entry.name;
      if (is_excluded_name(entry.name)) {
        decision.skip = SkipReason::excluded;
        plan.decisions.push_back(std::move(decision));
        continue;
      }
      if (!held_.empty()) {
        // Before anything else is looked at: this may be the very file whose Move's outcome is unknown.
        if (const auto held = held_.find(held_key(decision.source)); held != held_.end()) {
          decision.skip = SkipReason::needs_review;
          decision.detail = held->second;
          plan.decisions.push_back(std::move(decision));
          continue;
        }
      }
      if (entry.error) {
        // This one entry could not be looked at, so neither its kind nor its size is known: reported and skipped,
        // while the rest of the folder carries on.
        decision.skip = SkipReason::unreadable_file;
        decision.detail = entry.error.message();
        plan.decisions.push_back(std::move(decision));
        continue;
      }
      if (is_unfinished_download(entry)) {
        decision.skip = SkipReason::still_downloading;
        plan.decisions.push_back(std::move(decision));
        continue;
      }
      if (entry.kind != EntryKind::regular_file) {
        // Only plain files move. Folders (including destination folders inside a Source folder, so sorted files
        // are never re-sorted), app bundles and symbolic links stay where they are.
        decision.skip = SkipReason::wrong_kind_of_item;
        decision.detail = kind_of(entry);
        plan.decisions.push_back(std::move(decision));
        continue;
      }
      const Rule* rule = first_matching_rule({entry.name, entry.size_bytes}, rules.rules);
      if (!rule) {
        decision.skip = SkipReason::no_matching_rule;
      } else if (depth == PlanDepth::match_only) {
        decision.rule_name = rule->name;  // nothing more: no dates, no destination
      } else {
        decision.rule_name = rule->name;
        // Checked before a name is chosen, so a file that stays does not take a name from one that moves.
        const DestinationVerdict& verdict =
            destination_verdict(destinations, folder, source_id, source_disk, rule->destination, plan.source_folders);
        decision.skip = verdict.skip;
        decision.detail = verdict.detail;
        if (decision.skip) {
          // Destination problems are reported first, as they would stop the move even once the file is idle.
        } else if (!check_idle(decision, *rule, rules, plan.planned_at)) {
          // Waits for this Rule: the idle check comes after the match, so the file never falls through to a later
          // Rule. A file that is not idle yet costs no readiness wait.
        } else {
          candidates.push_back({plan.decisions.size(), rule->destination, source_id, source_disk, entry.size_bytes,
                                filesystem_.file_state(decision.source), rule, idle_hours_for(*rule, rules)});
        }
      }
      plan.decisions.push_back(std::move(decision));
    }
  }
  settle_and_name(plan, candidates, claimed);
  return plan;
}

const Planner::DestinationVerdict& Planner::destination_verdict(DestinationCache& cache,
                                                                const std::filesystem::path& source_folder,
                                                                const std::optional<FolderIdentity>& source_id,
                                                                std::optional<std::uint64_t> source_disk,
                                                                const std::filesystem::path& destination,
                                                                const SourceFolders& source_folders) const {
  const auto key = std::make_pair(source_folder.string(), destination.string());
  if (const auto it = cache.find(key); it != cache.end()) return it->second;
  DestinationVerdict verdict;
  verdict.skip = destination_problem(source_id, source_disk, destination, source_folders, verdict.detail);
  return cache.emplace(key, std::move(verdict)).first->second;
}

std::optional<SkipReason> Planner::destination_problem(const std::optional<FolderIdentity>& source_id,
                                                       std::optional<std::uint64_t> source_disk,
                                                       const std::filesystem::path& destination,
                                                       const SourceFolders& source_folders,
                                                       std::string& detail) const {
  if (!reserved_path_.empty() && at_or_below(filesystem_, destination, reserved_path_)) {
    return SkipReason::destination_reserved;
  }
  // Before the disk check: a folder that cannot be looked at has no known disk, which is not a different disk.
  if (const std::error_code error = filesystem_.destination_error(destination)) {
    detail = error.message();
    return SkipReason::destination_unchecked;
  }
  const std::optional<std::uint64_t> destination_disk = filesystem_.disk_of(destination);
  const std::optional<FolderIdentity> destination_id = filesystem_.folder_identity(destination);
  if (source_id && source_id == destination_id) return SkipReason::already_in_destination;
  // Another Source folder reached by another spelling or a link: files would pile into a folder that is itself
  // tidied, which `rules check` refuses when it is spelled the same.
  if (destination_id && source_folders.identities.contains(*destination_id)) return SkipReason::destination_is_source;
  // A Source folder that does not exist yet, which this move would create by another spelling or through a link.
  for (const std::filesystem::path& source : source_folders.paths) {
    if (at_or_below(filesystem_, destination, source) && at_or_below(filesystem_, source, destination)) {
      return SkipReason::destination_is_source;
    }
  }
  if (filesystem_.blocked_by_file(destination)) return SkipReason::destination_not_a_folder;
  // An unknown disk is not assumed to be the same one.
  if (!source_disk || !destination_disk || *source_disk != *destination_disk) return SkipReason::different_disk;
  return std::nullopt;
}

void Planner::settle_and_name(Plan& plan, const std::vector<Candidate>& candidates,
                              std::set<std::string>& claimed) const {
  // Readiness, second look, after one wait for every candidate in the Plan: a file whose size, modified time or
  // identity changed since the first look, or that can no longer be looked at, is left alone (never dropped, so
  // nothing goes unexplained). The destination is checked again, as it may have changed during the wait. Names
  // are then chosen in Plan order for the files that passed.
  if (candidates.empty()) return;
  clock_.wait(settle_wait_);
  // This second look's answers, fresh after the wait: each destination is looked at once more, not once per file.
  DestinationCache destinations;
  std::map<std::string, ExistingFolder> anchors;
  std::map<std::string, std::string> folder_keys;
  for (const Candidate& candidate : candidates) {
    Decision& decision = plan.decisions[candidate.index];
    const std::optional<FileState> now = filesystem_.file_state(decision.source);
    if (!now || !candidate.first_look) {
      decision.skip = SkipReason::unreadable_file;  // the same reason the idle check gives a file it cannot read
      decision.detail = "gone or unreadable while being checked";
      continue;
    }
    if (*now != *candidate.first_look || now->size_bytes != candidate.listed_size) {
      decision.skip = SkipReason::still_downloading;
      decision.detail = "changed while being checked";
      continue;
    }
    const DestinationVerdict& verdict = destination_verdict(destinations, decision.source_folder, candidate.source_id,
                                                            candidate.source_disk, candidate.folder,
                                                            plan.source_folders);
    decision.skip = verdict.skip;
    decision.detail = verdict.detail;
    if (decision.skip) continue;
    decision.seen.settled_as = now;
    decision.seen.rule = *candidate.rule;
    decision.seen.idle_hours = candidate.idle_hours;
    decision.seen.source_folder_seen = candidate.source_id;
    const std::string folder = candidate.folder.string();
    auto anchor = anchors.find(folder);
    if (anchor == anchors.end()) anchor = anchors.emplace(folder, nearest_existing_folder(candidate.folder)).first;
    decision.seen.destination_anchor = anchor->second.path;
    decision.seen.destination_anchor_seen = anchor->second.identity;
    auto key = folder_keys.find(folder);
    if (key == folder_keys.end()) key = folder_keys.emplace(folder, claim_folder_key(candidate.folder)).first;
    if (auto name = free_name(candidate.folder, key->second, decision.source.filename().string(), claimed)) {
      decision.destination = std::move(*name);
    } else {
      decision.skip = SkipReason::name_collision_unresolved;
    }
  }
}

}  // namespace foldaway
