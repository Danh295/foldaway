#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "clock.hpp"
#include "config.hpp"
#include "database.hpp"
#include "filesystem.hpp"
#include "planner.hpp"

namespace foldaway {

// What became of one Move of the Plan.
struct MoveOutcome {
  const Decision* decision = nullptr;  // into the Plan that was carried out
  std::filesystem::path destination;   // where the file went (moved), or where it was going
  std::optional<SkipReason> skip;      // set when it did not move
  std::string detail;                  // more about the skip; may be empty

  bool moved() const { return !skip.has_value(); }
};

struct RunOutcome {
  std::optional<std::int64_t> run_id;  // empty when nothing moved: such a pass leaves no Run
  std::vector<MoveOutcome> moves;      // one per Decision that was to move, in Plan order
  std::size_t moved_count() const;
};

// The Mover: the only module that changes files. It carries out a Plan with the intent-record protocol (ADR 0001):
// all Moves are saved as planned in one transaction, then for each one it checks the file and both folders again,
// makes any missing destination folder, renames the file without ever replacing anything (a taken name gives
// "name (2)"), and marks the Move done or failed. Every change goes through the Filesystem, one call each.
class Mover {
 public:
  // The highest "name (N)" counter tried before giving up on a name.
  static constexpr int kMaxCounter = 9999;

  Mover(Filesystem& filesystem, const Clock& clock, const Planner& planner, Database& database)
      : filesystem_(filesystem), clock_(clock), planner_(planner), database_(database) {}

  // Carries out the Plan's moves. rules is the RulesFile the Plan was made from (for idle times).
  RunOutcome carry_out(const Plan& plan, const RulesFile& rules);

 private:
  // Why the file can no longer move as planned, if anything changed since the Plan was made.
  std::optional<SkipReason> changed_since_plan(const Decision& decision, const RulesFile& rules,
                                               std::string& detail) const;
  MoveOutcome move_one(const Decision& decision, std::int64_t move_id, const RulesFile& rules);

  Filesystem& filesystem_;
  const Clock& clock_;
  const Planner& planner_;
  Database& database_;
  std::set<FolderIdentity> created_;  // destination folders this Run made, which the Plan could not have seen
};

}  // namespace foldaway
