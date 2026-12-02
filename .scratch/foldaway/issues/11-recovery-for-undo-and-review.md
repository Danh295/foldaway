# 11: Recovery for undo and review

**What to build:** An interrupted undo is recovered the same way, and a person can close a needs-review Move.

**Blocked by:** 10 Crash recovery for runs

**Status:** done

- [x] Crash-point tests for undo: after its intent is saved, after the reverse rename, after done.
  - Note: `tests/recovery_test.cpp` (`CrashPoint.Undo*`). "After done" is two files with the stop before the second rename (only renames are hooked). Also: a stopped undo settled by `run`, and an undo altered then stopped (needs review, kept out of undo).
- [x] `undo` of an interrupted Run works.
  - Note: an undo stopped before its rename is settled as interrupted and the next `undo` puts the file back; one stopped after its rename is settled as put back.
- [x] `review resolve <id>` marks a needs-review Move resolved and never touches a file.
  - Note: `src/review_command.*`. Migration 5 adds `resolved_at`; the state stays needs_review so the history shows it. Needs neither the Lock nor recovery (it changes only the record) and never makes a database. The id is the Move's: `log`'s Needs review list, recovery, `run` and `undo` now print "once you have looked: foldaway review resolve N". Errors: no such Move (exit 1), a Move that does not need review (exit 1; a planned one says the next `run` or `undo` settles it), already resolved (exit 0). `log` counts resolved Moves as "Resolved after review".
- [x] A Move whose outcome cannot be determined is marked needs-review and nothing is changed.
  - Note: reverse Moves too (the file at neither path unchanged, or at both).
- [x] From ticket 08: a reverse Move that is still planned (an undo that stopped) or needs review keeps its file out of every later undo (bare `undo` passes over it; `undo --run N` reports it as unsettled). Recovery must settle a stopped reverse Move by comparing file identity at both paths.
  - Note: `Mover::recover` now takes every planned Move; a reverse Move found put back goes through `mark_reversed` (the original becomes undone), found not moved becomes failed (interrupted, the original stays done and undoable), anything else needs review.
- [x] From ticket 08: `review resolve` must say whether resolving a needs-review reverse Move (or original Move) makes the original Move undoable again, and the tests must show it.
  - Note (decision for the user to confirm): resolving a reverse Move makes the Move it was putting back undoable again (bare `undo` and `undo --run M`; undo still checks the file's identity first, so nothing can be replaced). Resolving a sort Run's Move does not make it undoable (it was never recorded as moved); undo stops listing it. The command prints which applies. `tests/review_test.cpp`.
- [x] From ticket 08: `undo` runs recovery first, like every command that changes files, once ticket 10 lands.
  - Note (ticket 10): done; `undo` calls `recover_first` (`src/command_setup.*`). The fault hooks (`Sandbox::stop_before_rename` and friends) count undo's renames too.
- [x] From the ticket 10 review: until this ticket, a stopped undo's reverse Moves stay planned and its Run stays running, so recovery says nothing about it and `log` shows it "not finished: still going" indefinitely. `Database::unfinished_moves` leaves out reverse Moves and `interrupt_settled_runs` skips a Run with planned Moves; settle reverse Moves there (done through `mark_reversed`, failed, or needs-review) so the Run becomes interrupted.
  - Note: done in `unfinished_moves` (which now names the Move reversed); `interrupt_settled_runs` was unchanged.
- [x] From the ticket 10 review (user decided): the Planner skips any file at the path of an unresolved needs-review Move, with a new Skip reason "needs review" (added to GLOSSARY.md), so "nothing is changed until a person looks" holds within the same `run`; `review resolve` lifts the skip.
  - Note: `Planner::hold_for_review`, fed by `hold_files_needing_review` (`src/command_setup.*`) after recovery in `run`, and in the dry run when a database exists (read only, never made). Both the original and destination paths are held (an undo's reverse Move ends in a Source folder), compared with letter case and accents folded. The detail names the resolve command. A held file does not change the exit status.

## Outcome (2026-12-02)

Merged into local main, 303/303 tests pass with sanitizers on a clean build. /code-review medium ran (Codex retired). User decisions: resolving an undo's reverse Move makes the original Move undoable again (undo still checks identity), resolving a sort Run's Move does not; the needs-review hold covers files at held paths only (a different file may still move onto an empty held destination path; nothing can be lost); the dry run opens an existing database to read holds and may upgrade its schema, as `log` does. Database is at migration 5 (`resolved_at`).
