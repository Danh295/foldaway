#include "planner.hpp"

#include <CoreFoundation/CoreFoundation.h>

#include <algorithm>
#include <array>
#include <string_view>
#include <cctype>
#include <set>
#include <vector>

#include "idle.hpp"
#include "rule_engine.hpp"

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

std::string lowercase(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return text;
}

// A name folded the way a case-insensitive Mac disk compares names: accents written as one letter or as a letter
// plus a combining mark are made the same (Unicode decomposed form), then letter case is folded for every
// alphabet, not just A-Z. Text that is not valid UTF-8 falls back to A-Z lowercasing.
std::string fold_name(const std::string& text) {
  CFStringRef original =
      CFStringCreateWithBytes(nullptr, reinterpret_cast<const UInt8*>(text.data()),
                              static_cast<CFIndex>(text.size()), kCFStringEncodingUTF8, false);
  if (!original) return lowercase(text);
  CFMutableStringRef folded = CFStringCreateMutableCopy(nullptr, 0, original);
  CFRelease(original);
  if (!folded) return lowercase(text);
  CFStringNormalize(folded, kCFStringNormalizationFormD);
  CFStringFold(folded, kCFCompareCaseInsensitive, nullptr);
  const CFIndex length = CFStringGetLength(folded);
  CFIndex bytes = 0;
  CFStringGetBytes(folded, CFRangeMake(0, length), kCFStringEncodingUTF8, 0, false, nullptr, 0, &bytes);
  std::string out(static_cast<std::size_t>(bytes), '\0');
  CFStringGetBytes(folded, CFRangeMake(0, length), kCFStringEncodingUTF8, 0, false,
                   reinterpret_cast<UInt8*>(out.data()), bytes, nullptr);
  CFRelease(folded);
  return out;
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
  const std::vector<std::string> parts = folded_parts(path);
  const std::vector<std::string> folder_parts = folded_parts(folder);
  if (starts_with_parts(parts, 0, folder_parts)) return true;  // by spelling

  // By what the disk says: the folder is named by its nearest existing folder (the anchor) and the names below
  // that. path is at or below it if some existing folder at or above path is the anchor and path's names below
  // that folder start with the same names.
  std::size_t anchor_depth = folder_parts.size();
  std::optional<FolderIdentity> anchor;
  for (std::filesystem::path at = folder.lexically_normal();; at = at.parent_path(), --anchor_depth) {
    if (!at.has_filename() && at.has_relative_path()) at = at.parent_path();  // drop a trailing "/"
    if ((anchor = filesystem.folder_identity(at)) || !at.has_relative_path() || anchor_depth == 0) break;
  }
  if (!anchor) return false;
  const std::vector<std::string> below_anchor(folder_parts.begin() + static_cast<std::ptrdiff_t>(anchor_depth),
                                              folder_parts.end());
  std::size_t depth = parts.size();
  for (std::filesystem::path at = path.lexically_normal();; at = at.parent_path(), --depth) {
    if (!at.has_filename() && at.has_relative_path()) at = at.parent_path();
    if (filesystem.folder_identity(at) == anchor && starts_with_parts(parts, depth, below_anchor)) return true;
    if (!at.has_relative_path() || depth == 0) return false;
  }
}

// As in the RuleEngine, a leading dot starts a hidden name and a trailing dot ends one, so neither is an extension.
std::string with_counter(const std::string& name, int counter) {
  const std::string mark = " (" + std::to_string(counter) + ")";
  const auto dot = name.rfind('.');
  if (dot == std::string::npos || dot == 0 || dot + 1 == name.size()) return name + mark;
  return name.substr(0, dot) + mark + name.substr(dot);
}

std::string Planner::claim_key(const std::filesystem::path& folder, const std::string& name) const {
  // The folder is named by the identity of its nearest existing folder plus the parts below it that do not exist
  // yet, so two spellings of one folder (or a symbolic link to it or to a parent) share names. Letter case and
  // accent spelling are folded, the cautious choice because most Mac disks treat those names as the same.
  std::filesystem::path tidied = folder.lexically_normal();
  if (!tidied.has_filename() && tidied.has_relative_path()) tidied = tidied.parent_path();  // drop a trailing "/"
  std::filesystem::path at = tidied;
  std::string below = "/" + name;
  while (true) {
    if (const auto id = filesystem_.folder_identity(at)) {
      return fold_name(std::to_string(id->disk) + ":" + std::to_string(id->inode) + below);
    }
    if (!at.has_relative_path()) return fold_name(tidied.string() + "/" + name);
    below = "/" + at.filename().string() + below;
    at = at.parent_path();
  }
}

std::filesystem::path Planner::free_name(const std::filesystem::path& folder, const std::string& name,
                                         std::set<std::string>& claimed) const {
  // A prediction only: the real move (ticket 06) finds the name again by refusing to overwrite.
  for (int counter = 1;; ++counter) {
    const std::string candidate = counter == 1 ? name : with_counter(name, counter);
    if (filesystem_.exists(folder / candidate)) continue;
    if (claimed.insert(claim_key(folder, candidate)).second) return folder / candidate;
  }
}

bool Planner::check_idle(Decision& decision, const Rule& rule, const RulesFile& rules,
                         std::chrono::system_clock::time_point now) const {
  const std::optional<FileDates> dates = filesystem_.file_dates(decision.source);
  if (!dates) {
    decision.skip = SkipReason::unreadable_file;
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

bool Planner::still_settled(const Decision& decision) const {
  return decision.moves() && decision.settled_as && filesystem_.file_state(decision.source) == decision.settled_as;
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
        decision.skip = destination_problem(source_id, source_disk, rule->destination);
        if (decision.skip) {
          // Destination problems are reported first, as they would stop the move even once the file is idle.
        } else if (!check_idle(decision, *rule, rules, plan.planned_at)) {
          // Waits for this Rule: the idle check comes after the match, so the file never falls through to a later
          // Rule. A file that is not idle yet costs no readiness wait.
        } else {
          candidates.push_back({plan.decisions.size(), rule->destination, source_id, source_disk, entry.size_bytes,
                                filesystem_.file_state(decision.source), rule});
        }
      }
      plan.decisions.push_back(std::move(decision));
    }
  }
  settle_and_name(plan, candidates, claimed);
  return plan;
}

std::optional<SkipReason> Planner::destination_problem(const std::optional<FolderIdentity>& source_id,
                                                       std::optional<std::uint64_t> source_disk,
                                                       const std::filesystem::path& destination) const {
  const std::optional<std::uint64_t> destination_disk = filesystem_.disk_of(destination);
  if (!reserved_path_.empty() && at_or_below(filesystem_, destination, reserved_path_)) {
    return SkipReason::destination_reserved;
  }
  if (source_id && source_id == filesystem_.folder_identity(destination)) return SkipReason::already_in_destination;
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
    decision.skip = destination_problem(candidate.source_id, candidate.source_disk, candidate.folder);
    if (decision.skip) continue;
    decision.settled_as = now;
    decision.rule = *candidate.rule;
    decision.source_folder_seen = candidate.source_id;
    const ExistingFolder anchor = nearest_existing_folder(candidate.folder);
    decision.destination_anchor = anchor.path;
    decision.destination_anchor_seen = anchor.identity;
    decision.destination = free_name(candidate.folder, decision.source.filename().string(), claimed);
  }
}

}  // namespace foldaway
