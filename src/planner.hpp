#pragma once
#include <chrono>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <vector>

#include "clock.hpp"
#include "config.hpp"
#include "filesystem.hpp"

namespace foldaway {

// Why a file is left alone. Words come from GLOSSARY.md ("Skip reason").
enum class SkipReason {
  no_matching_rule,
  wrong_kind_of_item,
  different_disk,
  // The matching Rule's destination is the file's own Source folder, so there is nowhere to move it. Without this,
  // the file would collide with itself and be renamed "name (2)" on every Run.
  already_in_destination,
  // The matching Rule's destination, or a folder above it, is a regular file, so the move could never happen.
  destination_not_a_folder,
  // A name foldaway never plans, such as Finder's own ".DS_Store".
  excluded,
  // The file matches a Rule but is not idle yet; detail says how long is left. It waits for that Rule.
  not_idle_yet,
  // The file's dates could not be read (it vanished after listing, or no permission), so its idle time is unknown.
  unreadable_file,
  // The file's latest date is later than now, so its idle time cannot be told; detail names the date. Not moved while
  // it is, unless the Rule's idle time is 0, which moves a settled file whatever its dates say.
  date_in_future,
};

// How far a Plan goes for each file.
enum class PlanDepth {
  full,        // every check: destination, idle time, collision naming
  match_only,  // stop once the matching Rule is known: no dates, no destination. A file a Rule matches then has
               // rule_name set and neither skip nor destination. For `unsorted`, which only lists unmatched files.
};

// Plain words for a Skip reason, as printed: "no matching rule".
const char* describe(SkipReason reason);

// One decision of the Plan: a file that would move to a destination by a Rule, or an item left alone and why.
struct Decision {
  std::filesystem::path source_folder;  // the Source folder the item is in, as named in the rules file
  std::filesystem::path source;       // the item's full path inside its Source folder
  std::string rule_name;              // the Rule that matched (also for a skipped file); empty when none matched
  std::filesystem::path destination;  // the predicted full path, including any "name (2).pdf" counter; empty
                                      // when the item is left alone
  std::optional<SkipReason> skip;     // set when the item is left alone
  std::string detail;                 // more about the skip, e.g. "folder" for wrong_kind_of_item; may be empty

  // A match-only Plan leaves both skip and destination empty, so a move needs a destination too.
  bool moves() const { return !skip.has_value() && !destination.empty(); }
};

// A Source folder that could not be read at all, so none of its files are in the Plan.
struct SourceProblem {
  std::filesystem::path folder;
  std::error_code error;
};

struct Plan {
  std::chrono::system_clock::time_point planned_at;
  std::vector<Decision> decisions;  // Source folders in rules-file order, items in each sorted by name
  std::vector<SourceProblem> problems;
};

// The Planner: reads the Source folders through the Filesystem and asks the RuleEngine about each file. It only
// reads; nothing on disk changes. It takes the file system and the clock as inputs so tests can supply both.
class Planner {
 public:
  Planner(const Filesystem& filesystem, const Clock& clock) : filesystem_(filesystem), clock_(clock) {}

  Plan plan(const RulesFile& rules, PlanDepth depth = PlanDepth::full) const;

 private:
  // The first of "name", "name (2)", "name (3)"... in the folder that is neither on disk nor claimed by an earlier
  // file of this Plan; claims it.
  std::filesystem::path free_name(const std::filesystem::path& folder, const std::string& name,
                                  std::set<std::string>& claimed) const;
  // True if the file in decision is idle for rule at now (the Plan's one time); otherwise sets decision's Skip reason and detail.
  bool check_idle(Decision& decision, const Rule& rule, const RulesFile& rules,
                  std::chrono::system_clock::time_point now) const;
  // What a claimed destination name is remembered by, so two spellings of one folder share their names.
  std::string claim_key(const std::filesystem::path& folder, const std::string& name) const;

  const Filesystem& filesystem_;
  const Clock& clock_;
};

}  // namespace foldaway
