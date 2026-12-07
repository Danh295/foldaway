# 35: Questions: start and run --backlog as look and answer

**What to build:** `start` and `run --backlog` are split into a look call that returns what the Backlog question needs and an answer call on the same open locked Session; the CLI asks with today's prompt.

**Blocked by:** 33

**Status:** done

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Questions. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [x] The Lock is held from before the question until the answer is saved (and for `run --backlog`, through the Run)
- [x] `start`'s look returns the setup-summary Plan (and creates the default rules file as today); the timer advice is rendered by the CLI
- [x] The terminal check and reading answers happen only in the CLI adapter
- [x] Seam tests answer Yes and No without a terminal
- [x] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [x] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

## Outcome (2026-12-06)

583/583 tests pass with sanitizers after merging ticket 34 (9 of them new seam tests in `tests/questions_test.cpp`). No existing test file
edited; command text, order within each stream and exit statuses unchanged.

- **`start`** (`src/tidying_questions.cpp`, declared in `tidying.hpp`): `tidying::look_start(home, Filesystem&, const
  Clock&, const Hooks&) -> std::variant<StartQuestion, StartReport>` takes the Lock (refusing if held), makes/reads
  the rules file (`RulesPurpose::setup`), opens the Record, leaves out the data folder and makes the setup-summary
  Plan. `StartQuestion { report(); StartReport answer(bool tidy) && }`: Yes clears the cutoff, No keeps one already
  saved or saves the Plan's `planned_at`; then lets the Lock go. Still **no Recovery** for `start` (as ticket 20).
- **`StartReport`**: `Ended { answered, session_failed, rules_unusable, record_unreadable, answer_not_saved }` (report
  kinds, per the ticket 33 decision), `rules_notices`, `rules_problems`, `left_out` (kept apart so stderr keeps today's
  order: read notices, problems, session error, left-out notices), `session_error`, `optional<Plan> plan`,
  `database_error`, `tidy_backlog`. CLI: `print_start_look` and `start_exit_status` in `cli.cpp`.
- **`run --backlog`**: `tidying::look_backlog(home, Filesystem&, const Clock&, const Hooks&) ->
  std::variant<BacklogQuestion, RunReport>` = `begin_run` (manual) then the saved cutoff (a failed read ends
  `question_failed`). `BacklogQuestion { report(); cutoff(); std::variant<OpenRun, RunReport> answer(bool tidy) && }`:
  Yes with a cutoff clears it (a failed save ends `question_failed`); it returns the still-open Run so the CLI can print
  the confirmation line before the readiness wait, as today, then `OpenRun::finish()`. The Lock is held from the look
  through the Run.
- **Removed:** `OpenRun::record()`; `OpenRun::question_failed` is now private (used by the Backlog look/answer only).
  `cli.cpp` no longer catches `DatabaseError` and has no `recovery_shown`: `print_run(report, home, out, err)` lost its
  bool and `print_run_after_question` (all but Recovery, which `backlog_run` shows before the question) replaces it.
  `ask_backlog_at_start`, `ask_backlog_again` and `report_source_problems` deleted.
- **Renamed:** `src/start_command.{hpp,cpp}` -> `src/questions_text.{hpp,cpp}`: only text now (`print_plan_summary`,
  the intro/answer lines for each question, `print_no_backlog`, `print_timer_advice`, `kBacklogQuestion`). The terminal
  check and `ask_yes_no(std::cin, ...)` are in `cli.cpp` only (`backlog_run`, `start`).
- **Edge case, fixed but untested:** if the cutoff read fails after Recovery ran, `backlog_run` still prints Recovery's
  lines before the error, as the old code did. No seam can fail that read without a database fault hook.
