#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <system_error>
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
  std::string detail;                  // more about the skip or the needs-review; may be empty
  // The rename gave an error outside the known-safe list, so the file may or may not have moved: the Move is marked
  // needs-review and nothing more is done with it. Neither done nor skip is set.
  bool needs_review = false;
  std::int64_t move_id = 0;  // the Move's id in the record (0 if it was never saved)

  bool moved() const { return done; }
};

// Whether a failed rename certainly left the file where it was: the system refused it for a reason that means
// nothing happened (a taken name, another disk, no support for an exclusive rename, no permission, a missing path,
// a name too long, a read-only disk, a path part that is not a folder or a folder in the way, a bad argument, a loop
// of links, too many links). Any other error, such as an I/O error or a timeout on a network drive, may hide a rename that
// did happen, so the Move needs review instead of being marked failed. Shared by sort Runs, undo and recovery.
bool rename_error_is_known_safe(std::error_code error);

// Why undo left one file where it is. Words from describe(UndoSkip).
enum class UndoSkip {
  file_gone,             // nothing (or not a plain file) is where the Move put it
  file_changed,          // the file there is not the one that was moved: other size, modified time, disk or inode
  original_folder_gone,  // the folder it came from is no longer there; undo never makes it again
  original_taken,        // something is at the original path, so moving back would replace it
  different_disk,        // the rename would cross disks
  move_failed,           // the system refused the rename; detail gives its words
};
const char* describe(UndoSkip reason);

// What became of one file an undo meant to move back.
struct UndoMoveOutcome {
  std::filesystem::path from;  // where the file is (the original Move's destination)
  std::filesystem::path to;    // where it goes back to (the original Move's original path)
  bool done = false;           // the file was moved back
  bool needs_review = false;   // as MoveOutcome::needs_review
  std::int64_t move_id = 0;    // the reverse Move's id in the record
  std::optional<UndoSkip> skip;
  std::string detail;
};

struct UndoOutcome {
  // Whether undo took a Run, or why it took none (or found nothing in it to do).
  enum class Kind {
    tried,         // it tried to put back what it could of Run undoing: see moves and unsettled
    no_such_run,   // there is no Run with the number asked for; or, with none asked, no Run has files left to put back
    is_an_undo,    // the Run asked for is itself an undo, and undoing an undo is not supported
    nothing_left,  // Run undoing has nothing left to put back: every file it moved is already back
  };
  Kind kind = Kind::tried;
  std::int64_t undoing = 0;            // the Run being undone (for tried and nothing_left)
  std::optional<std::int64_t> run_id;  // the undo Run; empty when nothing moved back and nothing needs review
  std::vector<UndoMoveOutcome> moves;  // one per done Move it tried, in the order they were planned
  // Moves of the Run being undone whose outcome is unknown, and why: never touched.
  std::vector<UnsettledMove> unsettled;
  std::string database_error;  // as RunOutcome::database_error
  std::size_t moved_back() const;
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

// One file `fix` moves where the user said (ticket 14). Where undo puts it back and which Move it fixes are worked out
// by the Mover from the Record.
struct FixRequest {
  std::filesystem::path source;  // where the file is now
  FileState identity;            // what the file was when the user was asked; it must still be exactly this
  std::filesystem::path folder;  // where the user said it goes; made if missing
};

struct FixOutcome {
  std::optional<std::int64_t> run_id;  // empty when the file was left alone: such a pass leaves no Run
  std::filesystem::path destination;   // where the file went (done), or where it was going
  bool done = false;
  bool needs_review = false;  // as MoveOutcome::needs_review
  std::optional<SkipReason> skip;
  std::string detail;
  std::int64_t move_id = 0;
  std::string database_error;  // as RunOutcome::database_error
};

// What recovery found for one Move that was still planned when its Run stopped.
struct RecoveredMove {
  enum class Found {
    // At its original path, unchanged: marked failed (interrupted). For a sort Run the next scan plans it again; for
    // an undo the Move it was reversing stays done, so a later undo can put the file back.
    not_moved,
    moved,         // at its recorded destination, unchanged: marked done (for an undo, the reversed Move undone)
    needs_review,  // anything else: marked needs review, and nothing is touched
  };
  std::int64_t move_id = 0;
  std::int64_t run_id = 0;
  std::filesystem::path original;
  std::filesystem::path destination;
  Found found = Found::needs_review;
  std::string detail;  // for needs review, what was found
};

struct RecoveryOutcome {
  std::vector<RecoveredMove> moves;            // oldest first
  std::vector<std::int64_t> runs_interrupted;  // Runs now marked interrupted, oldest first
  bool any_needs_review() const;
  bool empty() const { return moves.empty() && runs_interrupted.empty(); }
};

// The Mover: the only module that changes files. It carries out a Plan with the intent-record protocol (ADR 0001):
// all Moves are saved as planned in one transaction, then for each one it checks the file and both folders again,
// makes any missing destination folder, renames the file without ever replacing anything (a taken name gives
// "name (2)"), and marks the Move done or failed. Every change goes through the Filesystem, one call each.
//
// It is made by a locked Session (LockedSession::mover), so the Lock is held and Recovery has run. It asks a Planner
// only where it re-checks (carry_out); recover, undo and fix need none.
//
// Every verb fails one way: a failure before any file is touched (reading the Record, saving the intent record) is
// thrown as DatabaseError, with nothing moved and nothing half-saved; a failure after (a record that cannot be written
// mid-Run) is the outcome's database_error, next to what did move, and the Run stays "running" for Recovery.
class Mover {
 public:
  // The highest "name (N)" counter tried before giving up on a name.
  static constexpr int kMaxCounter = Planner::kMaxCounter;

  // Carries out the Plan's moves, asking run_plan's Planner to re-check each one just before its rename. The idle
  // times are the ones the Plan saw.
  RunOutcome carry_out(const RunPlan& run_plan);

  // Undoes Run run, or with none the latest Run with files left to put back (the newest that is not an undo): a new
  // Run of kind undo whose Moves are the reverse of that Run's done Moves, through the same protocol (all saved as
  // planned first, then each file checked and renamed back without replacing anything). A file whose identity
  // changed, or whose original path is taken, is left where it is and the rest carry on. Each original Move becomes
  // undone in the same write that marks its reverse done. kind says when it took no Run, or found nothing left in it.
  UndoOutcome undo(std::optional<std::int64_t> run);

  // Recovery (ADR 0001): settles the Moves of Runs (sort or undo) that stopped part way, comparing each planned
  // Move's recorded identity with the file at its original path and at its recorded destination. Only one unchanged
  // copy, at the original path, makes it failed (interrupted); only one, at the destination, makes it done (for an
  // undo's Move, through mark_reversed); anything else makes it needs review. It only looks: no file is ever changed. Then each stopped Run with nothing left planned is
  // marked interrupted. No Run is still at work, as the Lock is held. Throws DatabaseError if the record cannot be
  // written; what was settled before stays settled, and the rest is settled next time. Called by the locked Session.
  RecoveryOutcome recover();

  // fix (ticket 14): a new Run of kind fix with one Move, through the same protocol (saved as planned first, the file
  // checked again, missing folders made, renamed without ever replacing anything, "name (2)" when taken). The Move's
  // original path is where the file is now, which recovery compares. If a done Move of foldaway's left the file where
  // it is (Record::move_that_left_it_here), the fix replaces that Move, and undo puts the file back where foldaway
  // first found it (story 43). The caller has checked the folder (Planner::fix_folder_problem).
  FixOutcome fix(const FixRequest& request);

  // Kept only for the existing mover_test and recovery_test (ticket 37): a Mover made by hand, with the Planner its
  // carry_out(plan, rules) re-checks with. rules is not read: the Plan's Decisions carry their idle times.
  Mover(Filesystem& filesystem, const Clock& clock, const Planner& planner, Database& database)
      : filesystem_(filesystem), clock_(clock), database_(database), planner_(&planner) {}
  RunOutcome carry_out(const Plan& plan, const RulesFile& rules);

 private:
  friend class LockedSession;
  Mover(Filesystem& filesystem, const Clock& clock, Database& database)
      : filesystem_(filesystem), clock_(clock), database_(database) {}

  RunOutcome carry_out(const Planner& planner, const Plan& plan);
  // Carries out one Move, filling in outcome (whose decision is set).
  void move_one(const Planner& planner, MoveOutcome& outcome, std::int64_t move_id);
  // Moves one file back for undo, filling in outcome.
  void move_back(UndoMoveOutcome& outcome, const DoneMove& original, std::int64_t move_id);

  Filesystem& filesystem_;
  const Clock& clock_;
  Database& database_;
  const Planner* planner_ = nullptr;  // only for the hand-made Mover's carry_out(plan, rules)
  std::set<FolderIdentity> created_;  // destination folders this Run made, which the Plan could not have seen
  SourceFolders source_folders_;  // the Plan's Source folders, which no file may be moved into
};

}  // namespace foldaway
