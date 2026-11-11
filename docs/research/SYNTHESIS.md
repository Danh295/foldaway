# Research synthesis: how to differentiate the file sorter

Date: 2026-11-06. Inputs: `01-prior-art.md`, `02-community-friction.md`, `03-standards.md`, `04-differentiators.md`
(written by four Codex research agents; each cites its sources, and uncertain claims are marked UNVERIFIED).
Constraint: C++20 fixed, about 25 hours, macOS first, teaching-heavy, systems-role portfolio.
Input for `/grill-with-docs`. Nothing here is decided yet.
Later additions: `05-macos-builtins.md` (2026-11-09) compares the project with Smart Folders, Folder Actions and Stacks.
`06-differentiation.md` (2026-11-11) adds Windows, Linux and third-party crash-recovery findings and states the point of
difference. **Decided 2026-11-11 (ADR 0004):** real users first, "leave it running" headline, `watch` and Homebrew in the
core, about 60 hours, renamed Tidemark. Where this file says Stowaway, read Tidemark.

**Caveat:** I read all four files for consistency across agents but did not re-open the cited URLs. Treat every cited
fact as "reported by the agent". Scores and hour estimates in file 04 are the agent's judgment, not measurements.

## What exists (so we do not claim novelty we do not have)

- Rules, dry-run, and no-overwrite are common (organize, Maid, Hazel). Undo is also common (Hazel 6, AI File Sorter,
  Desktop Janitor, Attic, AutoShelf).
- **Close stack competitors:** AI File Sorter is also C++20 + SQLite and runs on macOS, but is Qt/AI-driven.
  Desktop Janitor already combines watch, download-stability checks, a SQLite move ledger, and undo (Python, maturity unknown).
- **macOS built-ins** (file 05): Smart Folders and Stacks never move files, and Folder Actions leave undo, history,
  recovery and download checks to the user's own script. Shortcuts on macOS 26 adds a "files added to a folder" trigger,
  not researched in depth. Conclusion there: keep M1-M4, no pivot.
- A watch mode in a rules-based CLI is a real gap only against `organize` (open request since 2018). Maid and Hazel already watch.
- Duplicate finding is well covered (Czkawka, fclones, organize). Local AI, content rules, MCP, and learned rules are
  already occupied.

## What people want that is poorly served

Ranked by strength of evidence in file 02:

1. **Understand and reverse every move:** a log of rule, old path, new path, plus undo. Direct requests exist, and
   users report wrong-destination and logging problems.
2. **Automation that waits and fails loudly:** it skips partial downloads, and it reports permission errors. For example,
   organize under launchd prints "Nothing to do" when macOS denies access to Downloads.
3. **Respect existing structure:** exclusions, keeping filenames, deterministic user-written destinations.
4. **Find a file after it moved**, without relying on an AI to guess.
5. Reproducible install. This is cheap for a CMake build, but it is not a differentiator by itself.

Not established: that speed matters (no evidence of slow scans), and that "written in C++" matters to users. The agents
found no support for the idea that a lower-level language is a user-visible advantage here.

## Correctness facts that shape the design (file 03)

- **SQLite cannot make a filesystem move atomic.** Write an intent record first, rename, then record completion,
  and reconcile on restart.
- Use `renameatx_np(RENAME_EXCL)` so a move can never overwrite. Cross-volume moves are skipped in v1 because
  copy-then-unlink conflicts with "never delete".
- FSEvents is an invalidation signal, not a journal. Always reconcile with a scan, and persist the event ID only after
  the matching state is committed.
- "Download finished" is only a heuristic: skip `.crdownload`/`.part`/`.download`, then require stable size and mtime
  across repeated checks and re-check just before the move.
- Pin SQLite to a recent version: a 2026 WAL-reset corruption bug affects 3.7.0 through 3.51.2. Use `synchronous=FULL`
  for the journal. FTS5 is word search, not substring search, and the default tokenizer needs query quoting.
- Dependencies named: CLI11, toml++, spdlog, Catch2 or GoogleTest, BLAKE3 for hashing, bundled SQLite.

## Differentiator candidates

The differentiator is **trust you can demonstrate**, not speed or AI. Three alternative month-one builds
(not additive):

| | Positioning | Core of the 25 hours | Defers | Risk |
|---|---|---|---|---|
| **A (agents' recommendation)** | "A deterministic Downloads sorter that explains each move and reconciles an interrupted run." | Explainable dry-run plan; intent/complete journal; restart reconciliation; checked undo; FTS search joined to move history | `watch`, `dupes` | Low. Matches the strongest user evidence. |
| **B** | "A watcher that shows how its index catches up after downtime." | Basic safe mover and undo; incremental index; FSEvents with checkpoint and fallback scan | `dupes`, rich history | High. Watcher takes 8+ hours. |
| **C** | "One local index for sorting, history, and measured duplicate reports." | Safe mover and undo; history search; `dupes` with cache and benchmarks | `watch` | Medium. Overlaps Czkawka and fclones. |

The most defensible claim after building A is the exact tested behaviour, not "the first safe organizer".
Candidate demo: kill the process right after the rename, restart, find the file by its old name, and undo it. Show that an
occupied original path or an edited file makes undo refuse and skip without data loss.

## Impact on the handoff design (for grilling to decide)

- **Scope conflict:** the handoff lists `run, watch, undo, search, dupes, index, rules check`. The agents say five full
  commands plus a real differentiator do not fit in 25 hours. Something has to move: most likely `watch` and/or `dupes`
  become stretch goals.
- **Schema:** the handoff's `moves` table becomes an operation journal with states (planned, moved, completed,
  needs-review), a frozen rule snapshot and a file-identity snapshot; `files_fts` indexes old and new paths.
- **Classes:** add a pure planning step (`Plan` or `Planner`) separate from `Mover`, a `ReadinessPolicy`, and a
  reconciliation step on startup. `RuleEngine` still never touches files.
- **Commands:** `run --dry-run` becomes the "explain" output (matched rule, skip reason, collision). `search` returns
  current path, original path, rule and run id. A `history` or `explain <path>` command is worth discussing.
- **Rules format:** research favours a small TOML file (toml++) with named rules, deterministic precedence, and explicit exclusions.
- **Teaching value:** the crash-recovery protocol is strong interview material (state machines, durability,
  filesystem identity). That fits the stated goal better than raw performance.

## Open questions for `/grill-with-docs`

1. Pick A, B, or C (recommendation: A). Is `watch` in v1 or a stretch goal? Is `dupes` cut, or kept as a thin report?
2. Keep hash-based `dupes` at all, given it is the least differentiated command and Czkawka does it better?
3. Is "explain why a file was left alone" (pending, no match, excluded, conflict) a headline feature?
4. Project name, and whether the positioning line above is the README headline.
5. Confirm same-volume-only moves for v1.
6. Do you want a cheap extra after the core works: zsh completion or a launchd recipe, not both?
7. Validate demand cheaply: show the demo plan to two or three real Mac users before building the history search?
