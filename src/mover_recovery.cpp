// Recovery (tickets 10 and 11): the Mover settling the Moves of a Run (sort or undo) that stopped part way, by where
// the files really are (ADR 0001). It only looks at the disk; every decision it cannot make for certain is left to a person.
#include <algorithm>

#include "mover.hpp"

namespace foldaway {

bool RecoveryOutcome::any_needs_review() const {
  return std::any_of(moves.begin(), moves.end(),
                     [](const RecoveredMove& m) { return m.found == RecoveredMove::Found::needs_review; });
}

RecoveryOutcome Mover::recover() {
  RecoveryOutcome outcome;
  for (const UnfinishedMove& m : database_.unfinished_moves()) {
    // The very file that was planned: same disk, inode, size and modified time to the nanosecond. A rename keeps
    // all four, so a moved file still matches at its destination.
    const auto is_the_file = [&](const std::filesystem::path& path) {
      const std::optional<FileState> now = filesystem_.file_state(path);
      return now && *now == m.identity;
    };
    const bool at_original = is_the_file(m.original);
    const bool at_destination = is_the_file(m.destination);
    RecoveredMove found{.move_id = m.id, .run_id = m.run_id, .original = m.original, .destination = m.destination};
    if (at_original && !at_destination) {
      found.found = RecoveredMove::Found::not_moved;
      database_.mark_failed(m.id, "interrupted", clock_.now());
    } else if (at_destination && !at_original) {
      found.found = RecoveredMove::Found::moved;
      // A stopped undo's reverse Move that did happen: the Move it reverses becomes undone in the same write.
      if (m.reverses) {
        database_.mark_reversed(m.id, *m.reverses, clock_.now());
      } else {
        database_.mark_done(m.id, clock_.now());
      }
    } else {
      // Both (one file under two names) or neither (gone, changed, or replaced): never guess.
      found.found = RecoveredMove::Found::needs_review;
      found.detail = at_original ? "the Run stopped part way and the same file is at both paths"
                                 : "the Run stopped part way and the file is not at either path unchanged";
      database_.mark_needs_review(m.id, found.detail, clock_.now());
    }
    outcome.moves.push_back(std::move(found));
  }
  outcome.runs_interrupted = database_.interrupt_settled_runs(clock_.now());
  return outcome;
}

}  // namespace foldaway
