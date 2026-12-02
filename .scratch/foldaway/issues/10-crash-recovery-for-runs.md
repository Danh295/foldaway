# 10: Crash recovery for runs

**What to build:** If the program stops in the middle of a Run, the next command that changes files works out what happened and finishes the record or flags it, before any new work starts.

**Blocked by:** 08 Undo, 09 Run safety edges

**Status:** done

- [x] A test-build-only fault-injecting file system stops the program after the Nth change or alters a file at a chosen moment; it is chosen at compile time, never by an environment variable in the shipped program.
  - Note: `src/fault_filesystem.*`. `command_filesystem()` returns the real disk unless the program is built with `FOLDAWAY_TEST_HOOKS` (never in an optimised build); only then does it wrap the real disk and read `FOLDAWAY_TEST_STOP_BEFORE_RENAME`, `FOLDAWAY_TEST_STOP_AFTER_RENAME` and `FOLDAWAY_TEST_ALTER_BEFORE_RENAME`. The change counted is the rename attempt (one per name tried; making a destination folder is not counted, as the Mover asks for it on every Move even when the folder is there). A stop is SIGKILL, so nothing more of the program runs. Harness: `Sandbox::stop_before_rename`, `stop_after_rename`, `alter_before_rename`, `clear_faults`; the harness now strips every inherited `FOLDAWAY_TEST_` variable.
- [x] Recovery runs first in every command that changes files. A planned Move with the file at its original path and matching identity becomes failed (interrupted) and is planned again by the next scan; at the destination with matching identity it becomes done; anything else becomes needs-review and nothing is touched.
  - Note: `Mover::recover()` (`src/mover_recovery.cpp`), called through `recover_first` (`src/command_setup.*`) by `run` (manual and scheduled) and `undo`, after the Lock and the database and before planning or choosing what to undo; `fix` (ticket 14) should call the same helper. Not by the dry run or `log`, which change no file. It only reads the disk. The same unchanged file at both paths (a hard link) is needs-review too. A failed Move's reason is "interrupted". Once nothing of a Run is left planned it is marked interrupted; a Run all of whose Moves were found not moved is kept (it is invisible to `log` and undo anyway). With nothing to settle it writes nothing. If it cannot write the record, the command prints why and stops before anything new. A manual `run` or `undo` exits 1 when recovery flagged a Move as needing review; a scheduled run exits 0. `log` shows a settled Run as "(interrupted)".
  - Note: a stopped undo's reverse Moves are left untouched (still planned, Run still running): settling one must also mark the Move it reverses undone, which is ticket 11's. Undo already keeps such files out (ticket 08).
- [x] Crash-point tests: after the intent is saved, after the rename, after done, and between planning and moving; each restarts and checks the result.
  - Note: `tests/recovery_test.cpp`. "Between planning and moving" is the spec's "alters a file between planning and moving": the file is changed, then the program stops before the rename; the restart flags the Move needs-review and leaves the file. Also: `undo` after a stop puts the recovered file back; a scheduled run recovers and exits 0; recovery with an unwritable database starts nothing; the dry run does not recover; unit tests of every comparison case on a database set up by hand.
- [x] The re-estimate of the remaining work is written into this ticket when it is done.

## Re-estimate of the remaining work (tickets 11-15), 2026-12-01

Pace so far: tickets 01-10 took 3.5 weeks of calendar time (2026-11-07 to 2026-12-01), about 80 commits; once the core existed, each ticket was one implement-and-review cycle of roughly a day of work, with review rounds the larger part. Estimates below are working days on that pace, with the same review depth:

- 11 Recovery for undo and review: small to medium, 0.5-1 day. The fault hooks and `recover_first` are in place; the reverse-Move settling is a few lines (mark the reverse done and the original undone through `mark_reversed`, or failed), plus `review resolve`, a schema change if resolved needs its own state or column, and the "does resolving make it undoable again" rule from ticket 08. The design question there (what resolving means for undo) may need the user.
- 12 `status`: medium, 1-1.5 days. Many small criteria (service check, last-error clearing and storing changes, failed and needs-review lists, wider escaping).
- 13 `start` and Backlog: medium, 1 day. Needs a prompt seam (terminal or not) the harness can drive, and the Backlog cutoff in the Planner.
- 14 `fix` and Learned rules: the largest, 2-3 days. A new Run kind with two recorded paths, recovery and undo of fix Moves, Learned rules in the database and in the RuleEngine, and the `rules learned` commands.
- 15 `why`: small, 0.5-1 day once 14 is in.

Total for 11-15: about 5-7.5 working days, so M3's remaining CLI work fits the 1-2 month budget with room for ticket 16 (Homebrew and the timer) and M4. Risk: ticket 14's size, and decisions waiting on the user (review-resolve semantics, Learned-rule details).

## Outcome (2026-12-02)

Merged into local main, 279/279 tests pass with sanitizers on a clean build. /code-review medium ran (Codex retired). User decisions: the Planner skipping files at the path of an unresolved needs-review Move is ticket 11's job; a timer run that flags needs review exits 0 silently and `status` (ticket 12) lists it from the record; a recovered Run where nothing moved is kept, marked interrupted, out of `log` and `undo`.
