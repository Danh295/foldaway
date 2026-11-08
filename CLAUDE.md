# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Status

Ticket 01 (walking skeleton) is built: a program that prints help and a version, a subprocess test harness, and
sanitizer builds. Ticket 02 plumbing is built: TOML reading (`src/config.cpp`), `rules check`, a default rules file,
and the harness HOME override. The RuleEngine body (`src/rule_engine.cpp`) and its unit tests
(`tests/rule_engine_test.cpp`) are left for the developer to write by hand. Tickets live in `.scratch/stowaway/issues/`; work them blockers-first. Read `GLOSSARY.md`,
`docs/adr/`, and `docs/research/SYNTHESIS.md` before designing.

## Commands

Needs CMake 3.28+ and Apple clang (macOS). Dependencies are fetched at pinned revisions on first configure.

```
cmake -S . -B build -DSTOWAWAY_SANITIZE=ON && cmake --build build -j 8   # configure + build (sanitizers on; drop the flag for a plain build)
ctest --test-dir build --output-on-failure       # run all tests
./build/tests/stowaway_tests --gtest_filter='Cli.NoArguments*'   # run one test (or ctest --test-dir build -R NoArguments)
```

Tests run the real `stowaway` binary as a separate process through `tests/harness.hpp`. A `Sandbox` gives each test a
fresh temp folder with an empty Downloads folder and a database path; the program runs with that folder as its working
directory and `HOME` (so `~/Downloads` is the sandbox's Downloads and the rules file is `Sandbox::rules_path()`). It is
not yet told the database path (see ticket 05).
Sanitizers cover our code, not fetched dependencies. After editing a file within the same second as a build, `touch` it
or rebuild: make's timestamps can miss the change. CI is `.github/workflows/ci.yml` (macOS, sanitizers on).

## Project

Stowaway (name flagged: shares a name with a well-known Go pentest proxy; rename before the README if it matters).
A C++20 (OOP, CMake) macOS command-line sorter. Rules in a TOML file move files from source folders into destinations;
every move is journaled in SQLite so it can be explained, searched by old path, and undone. Pitch: "a sorter you can
leave running: it explains every move, survives crashes, catches up after downtime." Portfolio project for systems
roles, so the language is fixed at C++. Budget about 40 hours over 6-8 weeks.

Planned modules: Cli; Config; Planner (deep: scan, readiness, RuleEngine, collision naming); Mover (the only module
that changes files; owns the whole intent-record move protocol, reused by undo and recovery); Journal; Index; Database
(the only module touching SQLite; also holds the saved watcher position); Filesystem (real seam: real adapter plus a
test-build fault-injecting adapter); Watcher (real seam: FSEventsWatcher plus FakeWatcher). Rules at
`~/.config/stowaway/rules.toml`; database under `~/Library/Application Support/Stowaway/`. The spec is
`.scratch/stowaway/spec.md`.

Milestones: M1 rules and predicted dry run; M2 journaled move and undo; M3 crash recovery with crash-point tests;
M4 search, why, review; M5 foreground watch; M6 saved-position experiment (ships only if 5x faster than a full scan at
100,000 files), README. M1-M4 is the shippable product.
Stretch: `dupes` (report only), zsh completion or a launchd recipe.

Invariants: never delete, never overwrite (`name (2).pdf`), same-disk moves only, skip unfinished downloads, write the
intent record before moving, and flag anything unexplainable as needs-review instead of guessing.

## Workflow

- Differentiation research goes in `docs/research/`; `SYNTHESIS.md` there feeds `/grill-with-docs`.
- Flow: `/grill-with-docs` -> `/to-spec` -> `/to-tickets` -> per-ticket `/implement`. Issues are tracked as local
  markdown under `.scratch/` once `/setup-matt-pocock-skills` has run.
- `learn/` is a git-ignored teaching workspace. Explain choices in plain words, with no unexplained jargon, and
  have the user write the small pieces (rule matcher, SQL, tests) themselves.
- Commits and PRs carry no attribution lines. Do not push or publish anything without asking.

## Agent skills

### Issue tracker

Issues and specs are local markdown files under `.scratch/`. See `docs/agents/issue-tracker.md`.

### Triage labels

Default five-role vocabulary (`needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`). See `docs/agents/triage-labels.md`.

### Domain docs

Single-context: one `GLOSSARY.md` and `docs/adr/` at the repo root. See `docs/agents/domain.md`.
