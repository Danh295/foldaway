# 29: Mover keeps its own preconditions

**What to build:** The Mover can only be made from a locked Session, undo chooses its own Run, and every Mover verb reports failure one way.

**Blocked by:** 24, 28

**Status:** done

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Mover. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [x] The Mover is built from a locked Session; `recover` and `undo` need no Planner
- [x] Undo takes the latest undoable Run or Run N and reports "no such Run", "is an undo" and "nothing left to put back" as outcomes; the undo command loses its own choosing
- [x] `fix`'s put-back and the Move it fixes are worked out by the Mover from the Record
- [x] One failure channel: an error before any file is touched, a report field after; `carry_out` needs no second copy of the Rules
- [x] The intent-record protocol is unchanged; the existing Mover and crash-point tests pass unchanged
- [x] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [x] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

## Outcome (2026-12-06)

- **Made by the locked Session.** `LockedSession::mover()` takes no arguments and is the only way `src/` gets a Mover
  (its Session constructor is private, `friend class LockedSession`). `recover`, `undo` and `fix` need no Planner;
  `LockedSession::recover` and the undo and fix commands lost their throwaway Planners.
- **`carry_out(const RunPlan&)`**: the Planner comes with the call (it is asked only for the re-check). No second copy of
  the Rules: the matched Rule's idle time is saved at planning time in `SeenAtPlan::idle_hours`, and the new
  `Planner::intent(decision)` and `Planner::recheck(decision, source_folders, made_this_run, depth, detail)` read it.
  cli's Run changed by one line.
- **`undo(std::optional<std::int64_t> run)`** chooses its Run (the one asked, or `Record::latest_undoable_run`) and sets
  `UndoOutcome::kind`: `tried`, `no_such_run` (Run N does not exist, or with none asked no Run has files left: the
  command words the two cases differently, as before), `is_an_undo`, `nothing_left`. The undo command is now one call
  plus a switch; text, order and exit statuses unchanged.
- **fix**: `FixRequest` is just `{source, identity, folder}`. `Mover::fix` asks `Record::move_that_left_it_here` (under
  the second look's Lock, before the intent record) for the put-back and the Move it fixes. fix_command still
  classifies the file itself for its messages and its "changed while you answered" check; ticket 36 should move that
  into the fix look/do calls (its own `same_file` copy is still used by `name_on_disk` and the review hold).
- **One failure channel**, written down on the Mover: before any file is touched, `DatabaseError` is thrown (reading
  the Record, saving the intent record); after, the outcome's `database_error`. The code already kept to this; no new
  exception type, as callers' catches and text depend on `DatabaseError`.
- **Left for ticket 37** (existing tests call them, and test files may not change): the public hand-made
  `Mover(Filesystem&, const Clock&, const Planner&, Database&)` and `carry_out(const Plan&, const RulesFile&)` (rules
  not read) for mover_test and recovery_test; `Planner::intent(decision, rules)` and
  `Planner::recheck(decision, rules, ...)` for planner_recheck_test. `Planner::fix_folder_problem`'s unused Clock stays
  too, since planner_recheck_test passes one.
- Tests: `tests/mover_session_test.cpp` (the Mover as the locked Session makes it: each undo kind, latest Run chosen,
  undoing a fix puts the file back where foldaway first found it, or into its Source folder).
