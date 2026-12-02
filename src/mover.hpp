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
  std::int64_t undoing = 0;            // the Run being undone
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

// One file `fix` moves where the user said (ticket 14).
struct FixRequest {
  std::filesystem::path source;  // where the file is now
  FileState identity;            // what the file was when the user was asked; it must still be exactly this
  std::filesystem::path folder;  // where the user said it goes; made if missing
  // Where undo puts it back, when that is not source: where foldaway first found a file it moved (story 43).
  std::optional<std::filesystem::path> put_back;
  // The done Move that put the file where it is now, which this fix replaces: none for a file still in a Source folder.
  std::optional<std::int64_t> fixes;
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
class Mover {
 public:
  // The highest "name (N)" counter tried before giving up on a name.
  static constexpr int kMaxCounter = Planner::kMaxCounter;

  Mover(Filesystem& filesystem, const Clock& clock, const Planner& planner, Database& database)
      : filesystem_(filesystem), clock_(clock), planner_(planner), database_(database) {}

  // Carries out the Plan's moves. rules is the RulesFile the Plan was made from (for idle times).
  RunOutcome carry_out(const Plan& plan, const RulesFile& rules);

  // Undoes a Run: a new Run of kind undo whose Moves are the reverse of the given Run's done Moves, through the same
  // protocol (all saved as planned first, then each file checked and renamed back without replacing anything). A
  // file whose identity changed, or whose original path is taken, is left where it is and the rest carry on. Each
  // original Move becomes undone in the same write that marks its reverse done. The caller holds the Lock and has
  // checked that run_id is not itself an undo Run.
  UndoOutcome undo(std::int64_t run_id);

  // Recovery (ADR 0001): settles the Moves of Runs (sort or undo) that stopped part way, comparing each planned
  // Move's recorded identity with the file at its original path and at its recorded destination. Only one unchanged
  // copy, at the original path, makes it failed (interrupted); only one, at the destination, makes it done (for an
  // undo's Move, through mark_reversed); anything else makes it needs review. It only looks: no file is ever changed. Then each stopped Run with nothing left planned is
  // marked interrupted. The caller holds the Lock, so no Run is still at work. Throws DatabaseError if the record
  // cannot be written; what was settled before stays settled, and the rest is settled next time.
  RecoveryOutcome recover();

  // fix (ticket 14): a new Run of kind fix with one Move, through the same protocol (saved as planned first, the file
  // checked again, missing folders made, renamed without ever replacing anything, "name (2)" when taken). The Move's
  // original path is where the file is now, which recovery compares; request.put_back is where undo puts it. The
  // caller holds the Lock and has checked the folder (Planner::destination_problem).
  FixOutcome fix(const FixRequest& request);

 private:
  // How much the check before a rename looks at: everything, or (between "name (N)" attempts) all but the dates.
  enum class Depth { full, quick };
  // Why the file can no longer move as planned, if anything changed since the Plan was made.
  std::optional<SkipReason> changed_since_plan(const Decision& decision, const RulesFile& rules, Depth depth,
                                               std::string& detail) const;
  // Carries out one Move, filling in outcome (whose decision is set).
  void move_one(MoveOutcome& outcome, std::int64_t move_id, const RulesFile& rules);
  // Moves one file back for undo, filling in outcome.
  void move_back(UndoMoveOutcome& outcome, const DoneMove& original, std::int64_t move_id);

  Filesystem& filesystem_;
  const Clock& clock_;
  const Planner& planner_;
  Database& database_;
  std::set<FolderIdentity> created_;  // destination folders this Run made, which the Plan could not have seen
  SourceFolders source_folders_;  // the Plan's Source folders, which no file may be moved into
};

}  // namespace foldaway
