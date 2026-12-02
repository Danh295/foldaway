# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Status

Direction (ADR 0005, `docs/research/07-friction-and-ux.md`): foldaway is a quick 1-2 month project for terminal-comfortable
Mac users (first developers and CS students). Claude writes all the code, including the rule matcher; the user asks
questions to understand C++ and SQL as it goes. Ticket 01 (walking skeleton) and ticket 02 (TOML reading in
`src/config.cpp`, `rules check`, a default rules file, the harness HOME override, and the RuleEngine in
`src/rule_engine.cpp` with its unit tests) are built, as are ticket 03 (the dry run and the Planner), ticket 04 (idle
time from added, modified and last-opened dates) and ticket 05 (unfinished downloads: temp names and the two-look
readiness check), and ticket 06 (the journaled move: `run` with the Mover, Database, Lock and the Filesystem's
changing operations). Tickets live in
`.scratch/foldaway/issues/`; work them blockers-first. Read `GLOSSARY.md`, `docs/adr/`, and
`docs/research/SYNTHESIS.md` before designing.

## Commands

Needs CMake 3.28+ and Apple clang (macOS). Dependencies are fetched at pinned revisions on first configure.

```
cmake -S . -B build -DFOLDAWAY_SANITIZE=ON && cmake --build build -j 8   # configure + build (sanitizers on; drop the flag for a plain build)
ctest --test-dir build --output-on-failure       # run all tests
./build/tests/foldaway_tests --gtest_filter='Cli.NoArguments*'   # run one test (or ctest --test-dir build -R NoArguments)
```

Tests run the real `foldaway` binary as a separate process through `tests/harness.hpp`. A `Sandbox` gives each test a
fresh temp folder with an empty Downloads folder and a database path; the program runs with that folder as its working
directory and `HOME` (so `~/Downloads` is the sandbox's Downloads, the rules file is `Sandbox::rules_path()`, and the
database and lock file under `~/Library/Application Support/Foldaway/` are `Sandbox::database_path()` and
`Sandbox::lock_path()`; HOME is the only way the program is told them). Tests read the database with
`tests/db_reader.hpp`. The harness also sets `FOLDAWAY_TEST_SETTLE_SECONDS=0` so the
readiness check's 3-second wait is skipped; `Sandbox::set_settle_seconds` restores a real wait for one test. The
crash-point tests use `Sandbox::stop_before_rename`, `stop_after_rename` and `alter_before_rename`, which steer the
fault-injecting Filesystem (`src/fault_filesystem.hpp`) that `run` and `undo` use in a test build. `Sandbox::run`
gives the program `/dev/null` as standard input, which is not a terminal, so a command that asks (`start`,
`run --backlog`, `fix`) refuses instead of waiting and no test can hang on input. `Sandbox::run_with_answers` pipes
the given answer lines in (then end of input) and sets `FOLDAWAY_TEST_ASSUME_TERMINAL=1`, so `input_is_terminal()` in
`src/prompt.hpp` treats the pipe as a terminal. The program reads these variables only when built with the CMake option `FOLDAWAY_TEST_HOOKS`. It is on by default, except
for an optimised build type (`Release`, as Homebrew uses, `RelWithDebInfo`, `MinSizeRel`), where it defaults to off.
An optimised configuration never gets the hooks, even with the option on, and the tests are built only with them.
Sanitizers cover our code, not fetched dependencies. After editing a file within the same second as a build, `touch` it
or rebuild: make's timestamps can miss the change. CI is `.github/workflows/ci.yml` (macOS, sanitizers on).

## Project

Foldaway (formerly Stowaway, then Tidemark; MIT license). A C++20 (OOP, CMake) macOS command-line tool. Headline:
"foldaway tidies your Downloads once you're done with them, shows you what it moved, and puts anything back."
Rules in a TOML file move **idle** files (24 hours by default) from Source folders into destinations; each Run that
moves files leaves a Receipt; `undo` reverses a Run; `fix <file>` repairs one move and can add a Learned Rule (in the
database, never the rules file). `foldaway start` does first-time setup (dry-run summary, one question about the
Backlog); a 30-minute `brew services` timer runs `foldaway run`, which never prompts. Language stays C++ and the platform
macOS only. Budget 1-2 months.

Planned modules: Cli; Config; Planner (deep: scan, readiness, idle check, RuleEngine, collision naming); Mover (the
only module that changes files; owns the whole intent-record move protocol, reused by undo and recovery); Journal;
Receipt; Database (the only module touching SQLite); Filesystem (real seam: real adapter plus a test-build
fault-injecting adapter); Lock (one Run at a time). Stretch: Watcher (FSEventsWatcher plus FakeWatcher). Rules at
`~/.config/foldaway/rules.toml`; database under `~/Library/Application Support/Foldaway/`. The spec is
`.scratch/foldaway/spec.md`.

Milestones: M1 rules, dry run, idle check; M2 journaled move, undo, Receipt and `log`, lock (a small throwaway
prototype of Receipt, `fix`, notification and last-opened data comes first); M3 crash recovery, `start` and Backlog,
`status`, notifications, `fix` and Learned Rules, `unsorted`, `why`, Homebrew tap with the service timer (v0.1);
M4 2-3 real users, fixes, README and demo. Stretch: watcher, search by old path, saved position, menu-bar app, `dupes`.

Invariants: never delete, never overwrite (`name (2).pdf`), same-disk moves only, skip unfinished downloads, write the
intent record before moving, and flag anything unexplainable as needs-review instead of guessing.

## Workflow

- Differentiation research goes in `docs/research/`; `SYNTHESIS.md` there feeds `/grill-with-docs`.
- Flow: `/grill-with-docs` -> `/to-spec` -> `/to-tickets` -> per-ticket `/implement`. Issues are tracked as local
  markdown under `.scratch/` once `/setup-matt-pocock-skills` has run.
- Claude writes the code. When the user asks why, explain in plain words with no unexplained jargon.
- Commits and PRs carry no attribution lines. Do not push or publish anything without asking.

## Agent skills

### Issue tracker

Issues and specs are local markdown files under `.scratch/`. See `docs/agents/issue-tracker.md`.

### Triage labels

Default five-role vocabulary (`needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`). See `docs/agents/triage-labels.md`.

### Domain docs

Single-context: one `GLOSSARY.md` and `docs/adr/` at the repo root. See `docs/agents/domain.md`.
