#pragma once
#include <chrono>
#include <filesystem>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "filesystem.hpp"

namespace foldaway {

// The Journal's words (GLOSSARY.md): a Run is one pass that changes files, and each of its Moves is one file's
// relocation. The Database stores them; the Mover writes them as it works.

enum class RunKind { sort, undo };  // fix Runs come with their ticket

// A Move's state. needs_review: the outcome cannot be told (an unexpected rename error, or recovery could not tell),
// so nothing more is done until a person looks; a person can then mark it resolved (a mark beside the state, which
// stays needs_review so the history shows it). undone: a later undo Run moved the file back.
enum class MoveState { planned, done, failed, needs_review, undone };

// A Move as saved before its file is touched: the intent record.
struct PlannedMove {
  std::filesystem::path original;
  std::filesystem::path destination;  // the predicted path; replaced before each rename attempt if the name changes
  std::string rule_name;
  std::string rule_frozen;  // the Rule as it was, see frozen_rule()
  FileState identity;       // size, modified time, disk and inode when the Plan saw the file settled
  std::optional<std::int64_t> reverses;  // for an undo Run's Move: the done Move it moves back
};

// A done Move as an undo reads it back: where the file went, where it came from, and the identity it had then.
struct DoneMove {
  std::int64_t id = 0;
  std::filesystem::path original;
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
  std::string state;      // as stored: "planned", "done", "failed", "needs_review" or "undone"
  bool resolved = false;  // a needs-review Move a person has marked resolved
  std::filesystem::path original;
  std::filesystem::path destination;
  std::optional<std::int64_t> reversed_run;  // for an undo Run's Move: the Run of the Move it moves back
  std::string reversed_state;                // and that Move's state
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
  std::string state;   // "planned", "done", "failed", "needs_review" or "undone", as stored
  std::string reason;  // for a failed Move, why: the Skip reason's words, then any detail in brackets
  std::optional<std::int64_t> put_back_by;  // for an undone Move: the undo Run that moved it back
  bool resolved = false;  // for a needs-review Move: a person marked it resolved (`review resolve`)
};

// A Run as read back from the Journal, with its Moves (in the order they were planned) and its Skip counts.
struct RunRecord {
  std::int64_t id = 0;
  std::string kind;   // "sort", "undo" or "fix", as stored
  std::string state;  // "running", "finished" or "interrupted"
  std::chrono::system_clock::time_point started_at;
  std::optional<std::int64_t> undid;  // for an undo Run: the Run its Moves moved back
  std::vector<MoveRecord> moves;
  std::vector<SkipCount> skips;
};

}  // namespace foldaway
