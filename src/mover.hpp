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
  bool done = false;                   // the file was moved
  std::optional<SkipReason> skip;      // set when it was left alone
  std::string detail;                  // more about the skip; may be empty

  bool moved() const { return done; }
};

struct RunOutcome {
  std::optional<std::int64_t> run_id;  // empty when nothing moved: such a pass leaves no Run
  // One per Decision the Plan meant to move that the Mover got to, in Plan order: moved, or left alone by the check
  // just before the move. Decisions the Plan itself left alone are not here.
  std::vector<MoveOutcome> moves;
  // Set when a record could not be written mid-Run: the Mover stopped there, moves lists only what was settled
  // before, and the Run is left "running" for recovery.
  std::string database_error;
  std::size_t moved_count() const;
};

// The Mover: the only module that changes files. It carries out a Plan with the intent-record protocol (ADR 0001):
// all Moves are saved as planned in one transaction, then for each one it checks the file and both folders again,
// makes any missing destination folder, renames the file without ever replacing anything (a taken name gives
// "name (2)"), and marks the Move done or failed. Every change goes through the Filesystem, one call each.
class Mover {
 public:
  // The highest "name (N)" counter tried before giving up on a name.
  static constexpr int kMaxCounter = Planner::kMaxCounter;

  Mover(Filesystem& filesystem, const Clock& clock, const Planner& planner, Database& database)
      : filesystem_(filesystem), clock_(clock), planner_(planner), database_(database) {}

  // Carries out the Plan's moves. rules is the RulesFile the Plan was made from (for idle times).
  RunOutcome carry_out(const Plan& plan, const RulesFile& rules);

 private:
  // How much the check before a rename looks at: everything, or (between "name (N)" attempts) all but the dates.
  enum class Depth { full, quick };
  // Why the file can no longer move as planned, if anything changed since the Plan was made.
  std::optional<SkipReason> changed_since_plan(const Decision& decision, const RulesFile& rules, Depth depth,
                                               std::string& detail) const;
  // Carries out one Move, filling in outcome (whose decision is set).
  void move_one(MoveOutcome& outcome, std::int64_t move_id, const RulesFile& rules);

  Filesystem& filesystem_;
  const Clock& clock_;
  const Planner& planner_;
  Database& database_;
  std::set<FolderIdentity> created_;  // destination folders this Run made, which the Plan could not have seen
  SourceFolders source_folders_;  // the Plan's Source folders, which no file may be moved into
};

}  // namespace foldaway
