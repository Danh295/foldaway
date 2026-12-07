# 23: Planner: a Plan for a named purpose

**What to build:** Callers ask the Planner for a Plan for a Run, a preview, a setup summary or match only, with the needs-review holds, the Backlog cutoff and the reserved data folder taken from the Session, instead of configuring it step by step.

**Blocked by:** 22

**Status:** done

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Planner. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [x] The four purposes reproduce today's deliberate differences: a Run (readiness wait, everything), preview (dry run and `why`), setup summary (`start`: the Backlog shown, not held back), match only (`unsorted`)
- [x] Preview with an unreadable Record makes the Plan without holds and Learned rules and returns today's warning, naming the command, as a value
- [x] The readiness wait's length comes from the hooks module
- [x] No caller calls the Planner's setters; the shared preview helper and the hand-configured copies in `run` and `start` are deleted
- [x] Planner tests cover each purpose
- [x] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [x] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

Note: Holds and the Backlog cutoff come through the Session's temporary raw database until ticket 25.

## Outcome (2026-12-06)

463/463 tests pass with sanitizers (455 before, plus 8 new Planner purpose tests in `tests/planner_purposes_test.cpp`).
No existing test file edited; command text, order within each stream and exit statuses unchanged.

- **Purposes** are static members of `Planner` (declared in `planner.hpp`, defined in the new `src/planner_purposes.cpp`;
  `planner.hpp` forward-declares `LockedSession`, `Rules`, `Hooks`, so no header cycle):
  - `static RunPlan for_run(const LockedSession&, Rules&, const Hooks&)`: the session's Filesystem and Clock, the
    readiness wait from the hooks, the data folder (from the new `LockedSession::home()`) reserved, then holds →
    `rules.add_learned_rules` → Backlog cutoff read through `session.database()`, each applied as soon as it is read
    (today's order), then the Plan. `struct RunPlan { Planner planner; Plan plan; }`: the Planner comes back because
    the Mover still takes `const Planner&` for its re-check (until ticket 24). Throws `DatabaseError`; `real_run`'s
    catch (text and `update_last_error`) is unchanged. Called at today's point: after Recovery and `ask_backlog_again`.
  - `static PreviewPlan preview(home, Rules&, const Filesystem&, const Clock&, const Hooks&, const std::string& who)`:
    the same as a Run, read through an `UnlockedSession` it opens itself. `struct PreviewPlan { Plan plan;
    std::optional<std::string> warning; }`: the warning is today's whole sentence after "foldaway: ", raw, with `who`
    in it ("the dry run", "\"foldaway why\""); the CLI prints `"foldaway: " << printable(*warning)`, identical to
    before because the fixed words hold nothing printable changes. `SessionError` and `DatabaseError` are caught
    separately (as ticket 21 asked).
  - `static Plan setup_summary(const LockedSession&, Rules&, const Hooks&)`: as for a Run without the Backlog cutoff;
    `start` still never recovers. Throws `DatabaseError` to `start`'s unchanged catch.
  - `static Plan match_only(const RulesFile&, const Filesystem&, const Clock&)`: no holds (a held path would otherwise
    be checked before the match and drop out of `unsorted`'s list), no reserve, no wait. `unsorted` still adds the
    Learned rules itself with its own warning, since that is the Rules module's step, not the Planner's.
  - `static Planner for_folder_check(const Filesystem&, const Clock&, home)`: `fix`'s Planner with the data folder
    reserved, so no `src/` caller calls a setter. Ticket 24 replaces it with a Planner verb for the folder check.
- **Readiness wait:** `hooks.settle_wait.value_or(kSettleWait)` now lives in `planner_purposes.cpp`; `cli.cpp`'s
  `settle_wait` helper is deleted. `match_only` and `for_folder_check` keep the default (neither waits).
- **Setters stay public** (`reserve_folder`, `hold_for_review`, `leave_backlog_before`, the three-argument
  constructor) because the existing `planner_test.cpp` and `mover_test.cpp` call them; no file in `src/` outside the
  Planner calls them. Ticket 37 may narrow them once those tests can change.
- **Hold detail:** still `review_resolve_hint(move_id)`, so `planner_purposes.cpp` includes `review_command.hpp` and
  reads `Database::paths_needing_review()` and `backlog_cutoff()` through the Session's raw database. Ticket 25 moves
  these reads to the Record (and could move the hint wording with them).
- **Deleted:** `command_setup.{hpp,cpp}` (`hold_files_needing_review` now lives privately in `planner_purposes.cpp`),
  `cli.cpp`'s `preview_plan` (the dry run and `why` each print the leave-out notices, call `Planner::preview` and
  print its warning, in today's order), and the hand-configured Planners in `real_run` and `start`.
