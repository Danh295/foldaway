#include "planner.hpp"

#include <CoreFoundation/CoreFoundation.h>

#include <algorithm>
#include <array>
#include <string_view>
#include <cctype>
#include <map>
#include <set>
#include <vector>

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
//  - Name endings, compared without letter case: Chrome ".crdownload", Safari ".download" (a folder), Firefox
//    ".part", and the common ".partial" and ".tmp". Only general knowledge; none was observed in the prototype.
//  - A hidden ".com.<vendor>.<Browser>.<random>" file, as Brave writes (observed as ".com.brave.Browser.XXXXXX",
//    already at full size before it is renamed to the final name). Chrome likely does the same (unverified).
// The quarantine attribute is deliberately not used as a "finished" signal: its change on completion was seen once
// and is a guess (ADR 0006). The idle time covers anything this list misses.
constexpr std::array<std::string_view, 5> kUnfinishedEndings{".crdownload", ".download", ".part", ".partial", ".tmp"};
constexpr std::string_view kUnfinishedHiddenPrefix = ".com.";  // then <vendor>.<Browser>.<random>

bool is_unfinished_download_name(const std::string& name) {
  for (std::string_view ending : kUnfinishedEndings) {
    if (ends_with_ignoring_case(name, ending)) return true;
  }
  if (!name.starts_with(kUnfinishedHiddenPrefix)) return false;
  // ".com.brave.Browser.k2Lm9P": the vendor, the browser and the random part are each non-empty.
  const std::string_view rest = std::string_view(name).substr(kUnfinishedHiddenPrefix.size());
  const auto vendor_end = rest.find('.');
  if (vendor_end == std::string_view::npos || vendor_end == 0) return false;
  const auto browser_end = rest.find('.', vendor_end + 1);
  if (browser_end == std::string_view::npos || browser_end == vendor_end + 1) return false;
  return browser_end + 1 < rest.size();
}

// Whether an entry gets the readiness check's two looks: a plain file that no name rule has already left alone.
bool needs_settle_check(const FolderEntry& entry) {
  return entry.kind == EntryKind::regular_file && !is_excluded_name(entry.name) &&
         !is_unfinished_download_name(entry.name);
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

// "report.pdf" with counter 2 is "report (2).pdf"; "README" is "README (2)". The counter goes before the last
// extension only ("archive.tar (2).gz"); as in the RuleEngine, a leading dot starts a hidden name and a trailing dot
// ends one, so neither is an extension (".env (2)", "notes. (2)").
std::string with_counter(const std::string& name, int counter) {
  const std::string mark = " (" + std::to_string(counter) + ")";
  const auto dot = name.rfind('.');
  if (dot == std::string::npos || dot == 0 || dot + 1 == name.size()) return name + mark;
  return name.substr(0, dot) + mark + name.substr(dot);
}

}  // namespace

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

const char* describe(SkipReason reason) {
  switch (reason) {
    case SkipReason::no_matching_rule: return "no matching rule";
    case SkipReason::wrong_kind_of_item: return "wrong kind of item";
    case SkipReason::different_disk: return "different disk";
    case SkipReason::already_in_destination: return "already in its destination folder";
    case SkipReason::destination_not_a_folder: return "destination is not a folder";
    case SkipReason::excluded: return "excluded";
    case SkipReason::still_downloading: return "still downloading";
  }
  return "unknown";
}

bool Planner::still_settled(const Decision& decision) const {
  return decision.moves() && decision.settled_as && filesystem_.file_state(decision.source) == decision.settled_as;
}

Plan Planner::plan(const RulesFile& rules) const {
  Plan plan;
  plan.planned_at = clock_.now();
  std::set<std::string> claimed;        // destinations already given to earlier files in this Plan
  // Source folders already listed, so one named twice is listed (or reported) once: by identity when it is a
  // folder, otherwise by its tidied path.
  std::set<FolderIdentity> scanned;
  std::set<std::string> scanned_paths;
  struct Scanned {
    std::filesystem::path folder;
    std::optional<FolderIdentity> id;
    FolderListing listing;
  };
  std::vector<Scanned> sources;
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
    std::sort(listing.entries.begin(), listing.entries.end(),
              [](const FolderEntry& a, const FolderEntry& b) { return a.name < b.name; });
    sources.push_back({folder, source_id, std::move(listing)});
  }

  // Readiness, first look: the size and modified time of every plain file under an ordinary name, then one wait
  // for all of them. The second look is in the loop below.
  std::map<std::filesystem::path, std::optional<FileState>> first_look;
  for (const Scanned& source : sources) {
    for (const FolderEntry& entry : source.listing.entries) {
      if (needs_settle_check(entry)) {
        first_look[source.folder / entry.name] = filesystem_.file_state(source.folder / entry.name);
      }
    }
  }
  if (!first_look.empty()) clock_.wait(settle_wait_);

  for (const auto& [folder, source_id, listing] : sources) {
    const std::optional<std::uint64_t> source_disk = filesystem_.disk_of(folder);
    for (const FolderEntry& entry : listing.entries) {
      Decision decision;
      decision.source_folder = folder;
      decision.source = folder / entry.name;
      if (is_excluded_name(entry.name)) {
        decision.skip = SkipReason::excluded;
        plan.decisions.push_back(std::move(decision));
        continue;
      }
      if (is_unfinished_download_name(entry.name)) {
        // Checked before the kind of item, because Safari's unfinished download is a "name.download" folder.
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
      // Readiness, second look: anything that changed or vanished since the first look is still being written.
      const std::optional<FileState> before = first_look.at(decision.source);
      const std::optional<FileState> now = filesystem_.file_state(decision.source);
      if (!before || !now || *before != *now) {
        decision.skip = SkipReason::still_downloading;
        decision.detail = "changed while being checked";
        plan.decisions.push_back(std::move(decision));
        continue;
      }
      decision.settled_as = now;
      const Rule* rule = first_matching_rule({entry.name, now->size_bytes}, rules.rules);
      if (!rule) {
        decision.skip = SkipReason::no_matching_rule;
      } else {
        decision.rule_name = rule->name;
        // Checked before a name is chosen, so a file that stays does not take a name from one that moves.
        const std::optional<std::uint64_t> destination_disk = filesystem_.disk_of(rule->destination);
        if (source_id && source_id == filesystem_.folder_identity(rule->destination)) {
          decision.skip = SkipReason::already_in_destination;
        } else if (filesystem_.blocked_by_file(rule->destination)) {
          decision.skip = SkipReason::destination_not_a_folder;
        } else if (!source_disk || !destination_disk || *source_disk != *destination_disk) {
          decision.skip = SkipReason::different_disk;  // an unknown disk is not assumed to be the same one
        } else {
          decision.destination = free_name(rule->destination, entry.name, claimed);
        }
      }
      plan.decisions.push_back(std::move(decision));
    }
  }
  return plan;
}

}  // namespace foldaway
