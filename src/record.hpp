#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "database.hpp"
#include "journal.hpp"
#include "rule.hpp"

namespace foldaway {

// Whether a Move counts as moved: done, or done and since put back by an undo (undone). The one definition of it.
constexpr bool counts_as_moved(MoveState state) { return state == MoveState::done || state == MoveState::undone; }

// Whether a failed Move's stored reason is "move failed" (the system refused the rename), alone or followed by its
// words in brackets. Skip reasons are stored as their display words; this is the only match on that text.
bool is_move_failure(const std::string& reason);

// What `status` shows from the Record.
struct StatusFacts {
  struct LastRun {
    std::int64_t id = 0;
    RunKind kind = RunKind::sort;
    RunState state = RunState::running;
    Database::Time started_at;
    std::int64_t moved = 0;   // Moves that count as moved, those an undo since put back included
    std::int64_t undone = 0;  // of those, put back by an undo
    std::vector<MoveRecord> failed_moves;  // its failed Moves worth showing: the system refused them (move failed)
  };
  // The most recent Run, in any state, with a Move that counts as moved or one the system refused.
  std::optional<LastRun> last_run;
  std::optional<Database::LastError> last_error;
  std::vector<MoveRecord> needs_review;  // every needs-review Move not yet resolved, oldest first
  std::optional<Database::Time> backlog_cutoff;
};

// Everything foldaway has saved (GLOSSARY.md: Record), asked about in glossary words, with Move states, Run kinds and
// Run states as enumerations. A view: it does not own the database, which must outlive it. Reads throw DatabaseError.
//
// This ticket (25) covers status, `review resolve`'s lookup, the holds, the Learned rules, the Backlog cutoff and the
// Run undo takes; the Receipts (26), a file's story (27) and the small saves (28) follow.
class Record {
 public:
  explicit Record(Database& database) : database_(&database) {}

  // What `status` shows, read as today: the Run, failed Moves, last error and needs-review Moves in one go, then the
  // Backlog cutoff.
  StatusFacts status() const;

  // A Move by its id, as `review resolve` reads it, or nothing if there is none.
  std::optional<ReviewMove> move_for_review(std::int64_t move_id) const;

  // The original and destination paths of every needs-review Move not yet resolved: the holds a Run leaves alone.
  std::vector<ReviewHold> holds() const;

  // Every Learned rule, on or off, oldest first; only the enabled ones; the ones a fix Run added.
  std::vector<LearnedRule> learned_rules() const;
  std::vector<LearnedRule> enabled_learned_rules() const;
  std::vector<LearnedRule> learned_rules_added_by(std::int64_t run_id) const;

  // The Backlog cutoff, or nothing when every idle file is tidied.
  std::optional<Database::Time> backlog_cutoff() const;

  // A Run's kind, or nothing if there is no such Run.
  std::optional<RunKind> run_kind(std::int64_t run_id) const;
  // The Run a bare `undo` reverses: the newest sort or fix Run with a done Move no earlier undo left unsettled.
  std::optional<std::int64_t> latest_undoable_run() const;

 private:
  Database* database_;
};

}  // namespace foldaway
