# 34: Tidying: undo as a report

**What to build:** `undo` is a Tidying command that returns an Undo report (Recovery's outcome, what was put back, what was left and why, the Learned rules kept), rendered by the CLI as today.

**Blocked by:** 33

**Status:** done

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Command groups. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [x] No database still means "Nothing to undo" with nothing made
- [x] Undo's outcomes from the Mover map to today's messages and exit statuses in the CLI adapter
- [x] Seam tests for undo of the latest Run, of Run N, of an undo Run, and of a Run with nothing left
- [x] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [x] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

## Outcome (2026-12-06)

574/574 tests pass with sanitizers (10 of them new seam tests in `tests/tidying_undo_test.cpp`). No existing test file
edited; command text, order within each stream and exit statuses unchanged.

- **`tidying::undo(home, optional<int64_t> run, Filesystem&, const Clock&) -> UndoReport`** (`src/tidying.{hpp,cpp}`,
  added after the Run's part). The CLI passes the command Filesystem (`command_filesystem(hooks)`) and a SystemClock.
- **Every ending is a kind, as for a Run** (the ticket 33 decision): `UndoReport::Ended { tried, no_such_run,
  is_an_undo, nothing_left, session_failed, not_started }`. Recovery runs before the Mover's own before-anything
  failure, and its lines must still be shown, so `not_started` (reading the Record or saving the intent record failed:
  `database_error`) is a kind, not a throw.
- **No database** is `no_such_run` with an empty Recovery outcome: there is no separate "no Record" kind, as the text
  and exit status are the same ("Nothing to undo", or "There is no Run N" when one was asked). Nothing is made.
- **Report fields:** `asked` (the `--run` value; the renderer words no_such_run and is_an_undo from it), `session_error`,
  `recovery`, `database_error`, `undoing`, `run_id`, `moves` (`UndoMoveOutcome`, reused from the Mover: it holds no
  pointers), `unsettled` (`UnsettledMove`), `record_error` (the Mover's after-the-fact `database_error`),
  `learned_rules_kept` (enabled Learned rules the undone Run added, read under the Lock after the undo, `tried` only),
  `learned_rules_unreadable` (the database's words); `moved_back()`, `left()` (not put back + unsettled).
- **CLI adapter:** `print_undo(report, home, out, err)` in `src/tidying_text.{hpp,cpp}` (text moved verbatim from
  `undo_command.cpp` and `print_learned_rules_kept`). `undo_exit_status(const UndoReport&)` in `cli.cpp` is the one
  place undo's exit rules live (Recovery flagging needs review makes 1 once the Session opened).
- **Deleted:** `src/undo_command.{hpp,cpp}` and `print_learned_rules_kept` (learned_rules.{hpp,cpp}).
