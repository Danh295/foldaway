#pragma once
#include <chrono>
#include <filesystem>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "filesystem.hpp"

namespace foldaway {

// The Journal's words (GLOSSARY.md): a Run is one pass that changes files, and each of its Moves is one file's
// relocation. The Database stores them; the Mover writes them as it works.

// A time as the Record saves it.
using Time = std::chrono::system_clock::time_point;

// Anything the database refused, with a message fit to print. Record reads and saves, and the Mover's saves, throw it.
class DatabaseError : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// The last error a Run met (such as a Source folder it may not read, or a rules file it could not use), as lines of
// plain text exactly as they were (never escaped: `status` escapes them as it prints), with its time. A later error
// replaces it.
struct LastError {
  std::vector<std::string> lines;
  Time at;
};

enum class RunKind { sort, undo, fix };

// A Run's state: still at work (or stopped part way, until Recovery settles it), finished, or interrupted (Recovery
// settled it after it stopped part way).
enum class RunState { running, finished, interrupted };

// A Move's state. needs_review: the outcome cannot be told (an unexpected rename error, or recovery could not tell),
// so nothing more is done until a person looks; a person can then mark it resolved (a mark beside the state, which
// stays needs_review so the history shows it). undone: a later undo Run moved the file back.
enum class MoveState { planned, done, failed, needs_review, undone };

// Each value's word as stored and as printed ("sort", "needs_review"): one spelling, so reading the Record back and
// printing a state agree.
constexpr std::string_view word(RunKind kind) {
  switch (kind) {
    case RunKind::sort: return "sort";
    case RunKind::undo: return "undo";
    case RunKind::fix: return "fix";
  }
  return "";
}
constexpr std::string_view word(RunState state) {
  switch (state) {
    case RunState::running: return "running";
    case RunState::finished: return "finished";
    case RunState::interrupted: return "interrupted";
  }
  return "";
}
constexpr std::string_view word(MoveState state) {
  switch (state) {
    case MoveState::planned: return "planned";
    case MoveState::done: return "done";
    case MoveState::failed: return "failed";
    case MoveState::needs_review: return "needs_review";
    case MoveState::undone: return "undone";
  }
  return "";
}

// A Move as saved before its file is touched: the intent record.
struct PlannedMove {
  std::filesystem::path original;
  std::filesystem::path destination;  // the predicted path; replaced before each rename attempt if the name changes
  std::string rule_name;
  std::string rule_frozen;  // the Rule as it was, see frozen_rule()
  FileState identity;       // size, modified time, disk and inode when the Plan saw the file settled
  std::optional<std::int64_t> reverses;  // for an undo Run's Move: the done Move it moves back
  // For a fix Run's Move (story 43): where undo puts the file, which is where foldaway first found it, when that is
  // not original (the file was where an earlier Move put it). original stays where the file really was before the
  // fix, which recovery compares.
  std::optional<std::filesystem::path> put_back;
  // For such a fix Move: the done Move it replaces (the one that put the file where fix found it). Undoing the fix
  // marks that Move undone too.
  std::optional<std::int64_t> fixes;
};

// A done Move as an undo reads it back: where the file went, where it came from, and the identity it had then.
struct DoneMove {
  std::int64_t id = 0;
  std::filesystem::path original;     // where the file was just before this Move
  std::filesystem::path put_back;     // where undo puts it: original, or a fix Move's put-back path
  std::filesystem::path destination;
  std::string rule_name;
  std::string rule_frozen;
  FileState identity;
};

// What an undo of one Run has to work with: its done Moves, and the Moves whose outcome is not known (still planned,
// needs review, or an earlier undo of them left unsettled), which an undo never touches.
struct UnsettledMove {
  enum class Why {
    never_finished,  // still planned: the Run stopped before recording whether the file moved
    needs_review,    // the rename gave an unexpected error, so the file may or may not have moved
    undo_unsettled,  // done, but an earlier undo of it stopped or needs review, so it may already be back
  };
  std::int64_t id = 0;  // the Move of the Run being undone
  std::filesystem::path original;
  std::filesystem::path destination;
  Why why = Why::never_finished;
};

// A Move still planned when recovery runs: its Run stopped before recording whether the file moved.
struct UnfinishedMove {
  std::int64_t id = 0;
  std::int64_t run_id = 0;
  std::filesystem::path original;
  std::filesystem::path destination;  // the last path the Mover recorded before a rename attempt
  FileState identity;
  std::optional<std::int64_t> reverses;  // for an undo Run's Move: the done Move it was moving back
};

struct UndoableMoves {
  std::vector<DoneMove> done;
  std::vector<UnsettledMove> unsettled;  // in the order they were planned
};

// What a Run left alone for one Skip reason: how many items, and the first few of them by name (with any detail),
// saved with the Run because a rescan later cannot tell why a file was left alone.
struct SkipCount {
  static constexpr std::size_t kExamples = 3;
  std::string reason;                 // the Skip reason's words, as describe() gives them
  std::int64_t count = 0;
  std::vector<std::string> examples;  // at most kExamples, in Plan order
};

// A Move as `review resolve` reads it, with the Move it reverses (for an undo Run's Move).
struct ReviewMove {
  std::int64_t id = 0;
  std::int64_t run_id = 0;
  MoveState state = MoveState::planned;
  bool resolved = false;  // a needs-review Move a person has marked resolved
  std::filesystem::path original;
  std::filesystem::path destination;
  std::optional<std::int64_t> reversed_run;  // for an undo Run's Move: the Run of the Move it moves back
  std::optional<MoveState> reversed_state;   // and that Move's state
};

// A path of a needs-review Move not yet resolved (its original or its destination), which a Run leaves alone.
struct ReviewHold {
  std::filesystem::path path;
  std::int64_t move_id = 0;
};

// A Move as read back from the Journal, for the Receipt.
struct MoveRecord {
  std::int64_t id = 0;
  std::filesystem::path original;
  std::filesystem::path destination;
  std::string rule_name;
  MoveState state = MoveState::planned;
  std::string reason;  // for a failed Move, why: the Skip reason's words, then any detail in brackets
  std::optional<std::int64_t> put_back_by;  // for an undone Move: the undo Run that moved it back
  bool resolved = false;  // for a needs-review Move: a person marked it resolved (`review resolve`)
};

// A done Move of a sort or fix Run, as `fix` reads it back to tell whether foldaway moved a file.
struct MoveOfFile {
  std::int64_t id = 0;
  std::int64_t run_id = 0;
  std::filesystem::path original;
  std::filesystem::path put_back;  // where undo would put it: original, or a fix Move's put-back path
  std::filesystem::path destination;
  std::string rule_name;
};

// A Run as read back from the Journal, with its Moves (in the order they were planned) and its Skip counts.
struct RunRecord {
  std::int64_t id = 0;
  RunKind kind = RunKind::sort;
  RunState state = RunState::running;
  std::chrono::system_clock::time_point started_at;
  std::optional<std::int64_t> undid;  // for an undo Run: the Run its Moves moved back
  std::vector<MoveRecord> moves;
  std::vector<SkipCount> skips;
};

}  // namespace foldaway
