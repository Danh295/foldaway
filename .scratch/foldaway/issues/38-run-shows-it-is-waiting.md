# 38: `run` says it is waiting while it checks files are finished

**What to build:** `foldaway run` (and the dry run) show nothing for about 3 seconds while the settle check waits to see that files are no longer changing. In the ticket 18 demo, and for a new user, it looks as if the command has hung. Print one short line first, for example "Checking that files have finished downloading...", only in a terminal and only when the wait actually happens.

**Blocked by:** none

**Status:** done

- [x] A Run or dry run that waits on the settle check says so before waiting, in plain words from `GLOSSARY.md`.
- [x] The timer's Run (`run --scheduled`) stays silent unless it moves files or fails (its output goes to the service log).
- [x] Exact-text tests that cover this output are updated on purpose, and a test proves the line appears only when the wait happens.

Found by the ticket 18 demo worker (2026-12-06).

## Outcome (2026-12-20)

602/602 tests pass on a clean build with sanitizers. A manual `run`, `run --backlog` and `run --dry-run` print
`Checking that files have finished downloading...` (the glossary's Settled file: "judged finished downloading") just
before the readiness check's wait, and only when that wait happens: at least one file reached the check and the wait
is longer than 0.

Decisions:
- The line goes to **standard error**, not standard output, which holds only the result (so
  `foldaway run --dry-run > plan.txt` stays clean and the person still sees the line). It is said only when standard
  error is a terminal (`error_is_terminal()` in `src/prompt.cpp`).
- No command module changed: the CLI hands the Planner a `SayingClock` (in `src/cli.cpp`), a Clock that says the
  line and flushes it in `wait`. The Planner already waited only through its Clock, so the boundary that command
  modules never touch streams holds.
- `run --scheduled` gets a silent clock, so the service log never shows it.
- The hook `FOLDAWAY_TEST_ASSUME_TERMINAL` now also makes standard error count as a terminal (documented in
  `src/hooks.hpp` and `tests/harness.hpp`). No exact-text test changed: the harness's settle wait is 0, which says
  nothing. Five new tests in `tests/readiness_test.cpp` (1-second wait) prove the line for a Run and a dry run, and
  its absence with no file to check, outside a terminal, and for the timer's Run.
- Left out on purpose: `why` and `start` also wait for the check and say nothing. They are outside this ticket; the
  same clock would cover them in a line each.
