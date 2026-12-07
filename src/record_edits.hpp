#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>

#include "clock.hpp"
#include "journal.hpp"
#include "record.hpp"

namespace foldaway {

// Record edits (spec-core-reshape.md, Command groups): the commands that change only the Record, never a file. Each
// opens an unlocked Session (no Lock, no Recovery, never makes the data folder or the database), makes its one edit
// and returns a report. They follow Looking's pattern (looking.hpp): plain inputs, a report value, RecordUnreadable
// when the Record is there but cannot be read (opening, the lookup or the save), and the CLI renders the report and
// works out the exit status. "No Record yet" is not an error: there is then nothing to edit, so the report says the
// Move or the Learned rule does not exist.

// `review resolve <id>` (ticket 11): marks a needs-review Move resolved, once a person has looked.
struct ReviewResolveReport {
  enum class Outcome {
    no_such_move,          // no Move with this id (or no Record yet)
    does_not_need_review,  // move.state says what it is instead
    already_resolved,      // nothing saved
    resolved,              // saved now
  };
  // For a Move resolved now: what resolving means for undo.
  enum class Undo {
    // A Move of a sort or fix Run: it was never recorded as done, so undo leaves it alone; a Run no longer leaves alone
    // a file at its paths.
    never_recorded_as_done,
    // An undo Run's Move: the done Move it was putting back (Run move.reversed_run) is undoable again, since undo
    // checks the file's identity before it moves anything.
    putting_back_undoable_again,
    // An undo Run's Move whose Move it was putting back is not done (move.reversed_state), so undo is not changed.
    putting_back_unchanged,
  };

  Outcome outcome = Outcome::no_such_move;
  std::int64_t move_id = 0;  // the id asked for
  ReviewMove move;           // the Move as it was looked up (before resolving); empty for no_such_move
  Undo undo = Undo::never_recorded_as_done;  // meaningful only for resolved
};

// `rules learned off <id>` and `on <id>`: switch one Learned rule.
struct LearnedSwitch {
  std::int64_t id = 0;
  bool on = false;
};
struct LearnedSwitchReport {
  std::int64_t id = 0;  // the id asked for
  // The rule as it is now, and the others for its extension switching on turned off; nothing when there is no such
  // Learned rule (or no Record yet).
  std::optional<LearnedRuleSwitched> switched;
};

namespace record_edits {

// Resolving is stamped with clock's time. Throws RecordUnreadable.
ReviewResolveReport review_resolve(const std::filesystem::path& home, std::int64_t move_id, const Clock& clock);

// Throws RecordUnreadable.
LearnedSwitchReport switch_learned_rule(const std::filesystem::path& home, LearnedSwitch change);

}  // namespace record_edits
}  // namespace foldaway
