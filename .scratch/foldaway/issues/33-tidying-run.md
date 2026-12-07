# 33: Tidying: run as a report

**What to build:** `run` is a Tidying command that returns a Run report; the CLI adapter renders it, decides the exit status with today's rules in one place, and shows the banner after the Lock is let go.

**Blocked by:** 29, 30

**Status:** done

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Command groups; CLI adapter. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [x] The timer Run's order is kept inside the command: before-setup makes nothing and exits 0; the Lock is taken before reading the rules file; unusable rules are saved as the last error
- [x] The report holds Recovery's outcome, each Decision's result (moved, needs review, left alone and why, not tried), Source folders not read, and a record that could not be finished
- [x] Exit-status rules (timer vs manual, Recovery flagged needs review, last error not saved) live in the CLI adapter only
- [x] The banner is shown by the CLI adapter after the locked Session ends
- [x] Seam tests cover a Run that moves, one that moves nothing, a timer Run with the Lock held, and a record that stops part way
- [x] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [x] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

## Outcome (2026-12-06)

564/564 tests pass with sanitizers after merging tickets 31 and 32 (10 of them new Tidying tests in
`tests/tidying_test.cpp`). No
existing test file edited; command text, order within each stream and exit statuses unchanged.

- **Tidying module** (`src/tidying.{hpp,cpp}`): `tidying::run(home, bool scheduled, Filesystem&, const Clock&, const
  Hooks&) -> RunReport`, which is `begin_run` then `OpenRun::finish`. The caller passes the Filesystem (the CLI: the
  command Filesystem from `command_filesystem(hooks)`) and the Clock; tests pass their own.
- **Every way a Run ends is a report, not a thrown error.** A Run gathers facts on the way (a data folder left out on
  stderr, Recovery's lines on stdout) before it can fail, and a throw would have dropped them. `RunReport::Ended {
  carried_out, before_setup, lock_held, rules_unusable, session_failed, record_unreadable, intent_not_saved,
  question_failed }`, with the gathered facts: `rules_problems` (raw lines), `notices` (`RulesNotice`), `session_error`
  (`optional<SessionError>`), `recovery`, `database_error`, `items`, `source_problems`, `run_id`, `record_error` (the
  record stopped part way), `last_error_not_saved` (the database's words), `scheduled`; `moved()`,
  `needing_review()`. The looking.hpp pattern's "before anything, an error" therefore does not hold for `run`; the
  top comment of tidying.hpp says why. Ticket 34 (undo) can throw for its before-anything failures if it gathers
  nothing first.
- **Each Decision's result:** `RunItem { Result { moved, needs_review, left_alone, not_tried }, source_folder, source,
  rule_name, destination, skip, detail, move_id }`, in Plan order, built inside the command, so the report holds no
  pointer into a Plan (`MoveOutcome::decision`).
- **The timer's order** stays inside `begin_run`: manual reads the rules first; timer before-setup (nothing at the
  rules file or the data folder) ends `before_setup` making nothing; the timer takes the Lock (giving up quietly) before
  reading the rules file and saves unusable rules as the last error; then the Record, leave-out, Recovery.
- **CLI adapter:** `src/tidying_text.{hpp,cpp}`: `print_run(report, home, bool recovery_shown, out, err)` renders the
  report, text moved verbatim. Its stderr order covers every path: notices, rules problems, the session error line,
  "...; nothing was moved.", "could not save the last error", Source folders not read, the record that stopped.
  `run_exit_status(const RunReport&)` in `cli.cpp` is the one place the Run's exit rules live (timer vs manual,
  Recovery flagged needs review, last error not saved). `run_safety`'s `run_exit_status` is deleted; its
  source-problem text stays (the command saves it, `safety_unit_test` calls it). The banner is shown by `real_run`
  after `run` returns, and `finish` has let the Lock go by then.
- **`run --backlog`, interim until ticket 35:** `tidying::begin_run` returns `std::variant<OpenRun, RunReport>`.
  `OpenRun` holds the locked Session (Lock held, Recovery done) with `report()` (gathered so far), `record()` (for
  `ask_backlog_again`), `finish() &&` and `question_failed(words) &&`, and both of those let the Lock go. The CLI shows
  Recovery, asks, then finishes (`recovery_shown` stops a second rendering). Ticket 35 should replace `record()` and
  `question_failed` with a look (the saved cutoff) and an answer on `OpenRun`, and drop the CLI's `std::cin` use and
  `recovery_shown`.
- **Deleted from `cli.cpp`:** the old `real_run` body, `point_to_receipt` and `nothing_at` (now in tidying.cpp).
  tidying_text.cpp uses looking_text's `print_source_problems`, but keeps its own `print_left_alone` for a `RunItem`
  (looking_text's takes a `Decision`). Ticket 37 may merge the two.
- **Not moved:** `skip_counts` stays in `receipt.cpp`. It is the Mover's finish-time save input, not part of the
  report.
