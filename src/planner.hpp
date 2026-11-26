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
  // An unfinished download: a temporary download name, or a file whose size or modified time changed while it was
  // being checked (see Planner::settle_wait).
  still_downloading,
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
  // For a plain file that passed the readiness check: its size, modified time and identity at the second look, which
  // Planner::still_settled compares again just before the move.
  std::optional<FileState> settled_as;

  bool moves() const { return !skip.has_value(); }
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
  // The readiness check, a heuristic: a plain file under an ordinary name is settled only if its size and modified
  // time are the same on two looks this far apart (one wait for the whole Plan, even when idle_hours is 0). It
  // catches a download written under its final name that is still growing or was paused mid-write within the gap;
  // it cannot catch one paused for longer, which the idle time covers.
  static constexpr std::chrono::seconds kSettleWait{3};

  Planner(const Filesystem& filesystem, const Clock& clock, std::chrono::seconds settle_wait = kSettleWait)
      : filesystem_(filesystem), clock_(clock), settle_wait_(settle_wait) {}

  Plan plan(const RulesFile& rules) const;

  // The check just before a move: whether the file still has the size, modified time and identity (disk and
  // inode) the Plan saw. False for a
  // Decision that does not move or a file that changed or vanished since; such a file is then left alone as still
  // downloading.
  bool still_settled(const Decision& decision) const;

 private:
  // A file that would move once it passes the readiness check, with what the first look saw. Its destination name
  // is chosen only after the check, so a file that is still changing does not take a name from one that moves.
  struct Candidate {
    std::size_t index = 0;                // into Plan::decisions
    std::filesystem::path folder;         // the Rule's destination folder
    std::optional<FolderIdentity> source_id;
    std::optional<std::uint64_t> source_disk;
    std::uint64_t listed_size = 0;        // the size the listing gave, which the Rule was matched against
    std::optional<FileState> first_look;
  };
  // Waits once, looks at each candidate again, and either names its destination or leaves it alone with a reason.
  void settle_and_name(Plan& plan, const std::vector<Candidate>& candidates, std::set<std::string>& claimed) const;
  // Why a file in a Source folder (named by its identity and disk) could not move into this destination, if any.
  std::optional<SkipReason> destination_problem(const std::optional<FolderIdentity>& source_id,
                                                std::optional<std::uint64_t> source_disk,
                                                const std::filesystem::path& destination) const;

  // The first of "name", "name (2)", "name (3)"... in the folder that is neither on disk nor claimed by an earlier
  // file of this Plan; claims it.
  std::filesystem::path free_name(const std::filesystem::path& folder, const std::string& name,
                                  std::set<std::string>& claimed) const;
  // What a claimed destination name is remembered by, so two spellings of one folder share their names.
  std::string claim_key(const std::filesystem::path& folder, const std::string& name) const;

  const Filesystem& filesystem_;
  const Clock& clock_;
  std::chrono::seconds settle_wait_;
};

}  // namespace foldaway
