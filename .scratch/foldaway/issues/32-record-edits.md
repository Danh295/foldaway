# 32: Record edits: review resolve and rules learned on/off as reports

**What to build:** `review resolve` and `rules learned on/off` are Record-edit commands that return reports through an unlocked Session, rendered by the CLI as today.

**Blocked by:** 30

**Status:** done

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Command groups. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [x] "No such Move", "does not need review", "already resolved" and the undo-again advice are report facts
- [x] Neither command takes the Lock or runs Recovery, as today
- [x] Seam tests for both, following ticket 30's pattern
- [x] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [x] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

## Outcome (2026-12-06)

554/554 tests pass with sanitizers after merging core-reshape (tickets 29 and 31). That count includes 15 new
Record-edit tests in `tests/record_edits_test.cpp`. No existing test file was edited. Command text, order within each
stream and exit statuses are unchanged.

- **Record edits module** (`src/record_edits.{hpp,cpp}`):
  `record_edits::review_resolve(home, move_id, const Clock&) -> ReviewResolveReport` and
  `record_edits::switch_learned_rule(home, LearnedSwitch) -> LearnedSwitchReport`. Each opens its own unlocked Session,
  so it takes no Lock and runs no Recovery.
  - `ReviewResolveReport { Outcome outcome; move_id; ReviewMove move; Undo undo; }`, where
    `Outcome { no_such_move, does_not_need_review, already_resolved, resolved }` and
    `Undo { never_recorded_as_done, putting_back_undoable_again, putting_back_unchanged }`. The undo-again advice is
    `undo`, decided in the command; the printer only picks the text.
  - `LearnedSwitchReport { id; optional<LearnedRuleSwitched> switched; }`, where nothing means there is no such rule.
  - `LearnedSwitch` moved here from `learned_rules.hpp`.
  - "No Record yet" is not an error. It gives `no_such_move` or nothing switched, and nothing is made.
- **Errors:** both commands throw `RecordUnreadable`, which now lives in `record.hpp`, not `looking.hpp`; Looking still
  reaches it through its include. It covers opening, the lookup and the save, and the wording is unchanged.
- **Clock:** `review resolve` now takes the Clock as an input, and the CLI passes `SystemClock`. This settles ticket
  21's "still stamps with SystemClock" for this command.
- **CLI adapter:** the printers are in `src/record_edits_text.{hpp,cpp}`: `print_review_resolve(report, home, out, err)`
  and `print_learned_switch(report, home, out, err)`. Their text was moved verbatim. "No such ..." and "does not need
  review" go on err, as before. In `cli.cpp`, the Record edits run through ticket 31's `look(look_up, render, err)`.
  Two more `exit_status` overloads sit beside the Looking ones, the one place exit statuses are decided:
  - 0 when the review is resolved, was already resolved, or the rule was switched;
  - 1 otherwise;
  - 1 with `foldaway: ...` when the Record cannot be read.
- **Split by type** (orchestrator item "32/37"): `UnlockedSession::record()` now returns an `UnlockedRecord`
  (`record.hpp`). It inherits `Record` privately and exposes every read plus `resolve_review` and
  `switch_learned_rule`, but not `keep_backlog_cutoff`, `clear_backlog_cutoff`, `add_learned_rule` or
  `save_last_error`. `reads()` hands the plain `const Record&` to code that takes one: Looking's `read_record`,
  `looking::unsorted`'s Learned rules and the preview's `take_from_record`. Concept checks in `record_edits_test.cpp` prove it.
  The locked saves stay on `Record` itself, because existing tests call them on `Record(database)`. The locked Session
  still hands out a full `Record`.
- **Proven at the seam:** the commands do not wait for a held Lock, and run no Recovery. The planned-Move test would
  fail if Recovery ran, because Recovery settles a planned Move.
- **Renamed:** `review_command.{hpp,cpp}` became `review_hint.{hpp,cpp}`, holding only `review_resolve_hint`. Every
  include was updated.
- **Deleted:** `review_resolve_command` and `switch_learned_rule_command`.
- **Left alone:** the over-long `rules learned on/off` subcommand line in `cli.cpp` was already there before this ticket.
