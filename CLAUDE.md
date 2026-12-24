# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Status

Direction (ADR 0007, which replaces ADR 0005's audience and budget): no outside users for now. The user uses foldaway
themselves and builds a full TUI and a working GUI on the reshaped core before inviting anyone; no budget is set.
Claude writes all the code, including the rule matcher; the user asks
questions to understand C++ and SQL as it goes. Tickets live in `.scratch/foldaway/issues/`, each with its Status
and an Outcome section recording the decisions made; work them blockers-first. Read `GLOSSARY.md`, `docs/adr/`, and
`docs/research/SYNTHESIS.md` before designing. Reviews check `CODING_STANDARDS.md`.

## Commands

Needs CMake 3.28+ and Apple clang (macOS). Dependencies are fetched at pinned revisions on first configure.

```
cmake -S . -B build -DFOLDAWAY_SANITIZE=ON && cmake --build build -j 8   # configure + build (sanitizers on; drop the flag for a plain build)
ctest --test-dir build --output-on-failure       # run all tests
./build/tests/foldaway_tests --gtest_filter='Cli.NoArguments*'   # run one test (or ctest --test-dir build -R NoArguments)
```

Tests run the real `foldaway` binary as a separate process in a throwaway HOME; before writing a test, read the
comment at the top of `tests/harness.hpp` (Sandbox, test hooks, crash points, answering prompts). Test hooks exist
only in builds with the CMake option `FOLDAWAY_TEST_HOOKS`, which an optimised (`Release`, Homebrew) build never gets,
so tests are built only without optimisation. Sanitizers cover our code, not fetched dependencies (but FTXUI is
built with AddressSanitizer too, since lists pass between it and our code). After editing a file within the same second as a build, `touch` it
or rebuild: make's timestamps can miss the change. CI is `.github/workflows/ci.yml` (macOS, sanitizers on).

## Project

Foldaway (formerly Stowaway, then Tidemark; MIT license). A C++20 (OOP, CMake) macOS command-line tool. Headline:
"foldaway tidies your Downloads once you're done with them, shows you what it moved, and puts anything back."
Rules in a TOML file move **idle** files (24 hours by default) from Source folders into destinations; each Run that
moves files leaves a Receipt; `undo` reverses a Run; `fix <file>` repairs one move and can add a Learned Rule (in the
database, never the rules file). `foldaway start` does first-time setup (dry-run summary, one question about the
Backlog); a 30-minute `brew services` timer runs `foldaway run`, which never prompts. Language stays C++ and the platform
macOS only.

Modules (ADR 0007, `.scratch/foldaway/spec-core-reshape.md`): command groups that take plain inputs and return
reports, never touching streams or standard input: Looking (`looking`: dry run, `why`, `unsorted`, `status`, `log`,
`rules learned`), Tidying (`tidying`, `tidying_questions`, `tidying_fix`: `run`, `run --backlog`, `undo`, `start`,
`fix`) and Record edits (`record_edits`: `review resolve`, `rules learned on/off`). Session (unlocked or locked by the
Lock; the only way to the Record; the locked one runs Recovery first and makes the Mover); Rules (one read per purpose,
over the Config parser and the RuleEngine); Planner (deep: scan, readiness, idle check, collision naming, holds, the
re-check before each rename); Record (typed reads and small saves of everything saved; Journal types in `journal.hpp`);
Mover (the only module that changes files, through the Filesystem; owns the intent-record protocol for carry out,
undo, fix and recovery); Database (the only module touching SQLite; private adapter of the Record and the Mover);
Filesystem (real seam: real adapter plus a test-build fault-injecting adapter); Lock; Hooks (every test hook, read
once). CLI adapter: `cli` parses, asks the questions (`prompt`) and works out exit statuses; the `*_text` renderers
(`looking_text`, `tidying_text`, `tidying_fix_text`, `questions_text`, `record_edits_text`, `receipt_text`,
`learned_rules_text`, `session_report`) print reports through the text kit (`text`, `printable`, `paths`).
TUI adapter (its own library, `foldaway_tui`; bare `foldaway` opens it, from `main`, when standard input and output are
both terminals): `tui_state` (keys, ticks and results in; what to start next out), `tui_screens` (draws a State at a
window size, colours by meaning), `tui_refresh` (the looks one refresh runs), `tui` (the shell: loop and background
work, untested, so it decides nothing). `tests/tui_screen.hpp` says how its tests are written. Try it by hand only with
HOME set to a throwaway folder.
`tests/boundaries_test.cpp` enforces the SQLite, Database, file-changing, stream and FTXUI boundaries. Rules at `~/.config/foldaway/rules.toml`; database under
`~/Library/Application Support/Foldaway/`. The spec is `.scratch/foldaway/spec.md`.

Milestones: M1 rules, dry run, idle check; M2 journaled move, undo, Receipt and `log`, lock (a small throwaway
prototype of Receipt, `fix`, notification and last-opened data comes first); M3 crash recovery, `start` and Backlog,
`status`, notifications, `fix` and Learned Rules, `unsorted`, `why`, Homebrew tap with the service timer (v0.1);
then the core reshape (`.scratch/foldaway/spec-core-reshape.md`, done); next the TUI and GUI (ADR 0007; ADR 0008: TUI first in FTXUI, opened by bare `foldaway`, GUI route chosen after it; spec `.scratch/foldaway/spec-tui.md`). Ticket 17 (user
validation) waits for them. Stretch ideas (watcher, search by old path, menu-bar app, `dupes`...) live in
`docs/future-ideas.md`.

Invariants: never delete, never overwrite (`name (2).pdf`), same-disk moves only, skip unfinished downloads, write the
intent record before moving, and flag anything unexplainable as needs-review instead of guessing.

## Workflow

- Differentiation research goes in `docs/research/`; `SYNTHESIS.md` there feeds `/grill-with-docs`.
- Flow: `/grill-with-docs` -> `/to-spec` -> `/to-tickets` -> per-ticket `/implement`. Issues are tracked as local
  markdown under `.scratch/` once `/setup-matt-pocock-skills` has run.
- Claude writes the code. When the user asks why, explain in plain words with no unexplained jargon.
- Commits and PRs carry no attribution lines, with one exception: when the commit's author isn't Danny (a cloud session
  commits as Claude), end the message with `Co-authored-by: Danny <79547297+Danh295@users.noreply.github.com>` so the
  commit counts on his GitHub contributions. Never credit Claude or any AI. Do not push or publish anything without asking.

## Agent skills

### Issue tracker

Issues and specs are local markdown files under `.scratch/`. See `docs/agents/issue-tracker.md`.

### Triage labels

Default five-role vocabulary (`needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`). See `docs/agents/triage-labels.md`.

### Domain docs

Single-context: one `GLOSSARY.md` and `docs/adr/` at the repo root. See `docs/agents/domain.md`.
