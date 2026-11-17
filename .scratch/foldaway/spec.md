Status: ready-for-agent

# Foldaway: a sorter you can leave running

Headline: the Downloads sorter you can leave running. It waits for downloads, tells you why it moved each file, and can undo any run, even after a crash. First audience: terminal-comfortable Mac users; interviewers second (ADR 0004). Where it differs from other tools: `docs/research/06-differentiation.md`.

## Problem Statement

A person's Downloads folder fills with files they have to sort by hand. Existing sorters (Hazel, organize, Maid and newer AI tools) move files, but users report they cannot tell *why* a file went where it did, cannot get it back after something goes wrong, and cannot trust an unattended watcher: it may grab a download that is still arriving, silently do nothing when macOS denies access, or leave its history disagreeing with the disk after a crash. They want automation they can leave running and still trust.

## Solution

Foldaway is a macOS command-line sorter. The user writes rules in a small config file; Foldaway moves files from their source folders into destination folders by those rules. A dry run predicts every decision before anything happens, and every real move is recorded. A run can be undone. If the program stops mid-run, the next start works out exactly what happened and finishes the record or flags it for a human. Every file can be found by its current or any earlier path. A watcher keeps sorting new arrivals. Foldaway never deletes and never overwrites.

## Commands

- `run [--dry-run]`: sort the source folders now. With the flag it prints the prediction and changes nothing, including the database.
- `undo [--run N]`: reverse the last sort run, or run N.
- `search <text>`: find files by current or original name or path.
- `why <path or name>`: show which rule moved a file, or why it was left alone.
- `review`: list moves that need review; `review resolve <id>` marks one resolved without touching any file.
- `watch`: keep sorting as files arrive.
- `rules check`: validate the rule file.

## User Stories

1. As a user, I want to write my sorting rules in a plain text file, so that I control where my files go.
2. As a user, I want a sensible default rule file created for me, so that I can start without writing anything.
3. As a user, I want each rule to have a name, so that explanations and history say which rule acted.
4. As a user, I want the first matching rule in file order to win, so that behaviour is predictable.
5. As a user, I want to match files by extension, name pattern (glob), size, and age, so that I can express common sorting habits.
6. As a user, I want age to be measured from the file's modified date and documented as such, so that I know a freshly downloaded file with an old date can match an age rule.
7. As a user, I want a `rules check` command that validates my rule file, so that I find typos and unknown fields before anything moves.
8. As a user, I want `rules check` to reject destinations that are not absolute or do not start with `~/`, or that contain `..`, so that a rule cannot send files somewhere unintended.
9. As a user, I want missing destination folders to be created automatically and never removed afterwards, so that I do not set up folders by hand and nothing is ever deleted.
10. As a user, I want to name one or more source folders, defaulting to Downloads, so that I choose what is sorted.
11. As a user, I want only files directly inside a source folder to be sorted, so that my existing folder structure is left alone.
12. As a user, I want directories, symbolic links, and app bundles skipped with a stated reason, so that nothing surprising is moved.
13. As a user, I want destination folders inside a source folder never to be re-sorted, so that files do not loop.
14. As a user, I want a dry run that prints each file, the rule that matched, and the predicted destination, so that I can check before anything moves.
15. As a user, I want the dry run to state why a file would be skipped (still downloading, no matching rule, wrong kind of item, different disk), so that I understand every non-move.
16. As a user, I want the dry run to change nothing on disk and nothing in the database, so that previewing is always safe and never counts as a run.
17. As a user, I want the real run to plan again from the current state and to report any difference from an earlier dry run with a reason, so that I am never misled by a stale preview.
18. As a user, I want a name clash resolved by adding a counter (`name (2).pdf`), found by the move itself refusing to overwrite rather than by comparing names, so that no file is overwritten even on a case-insensitive disk.
19. As a user, I want files still being downloaded (`.crdownload`, `.part`, `.download`, or still changing) left alone, so that I never get half a file.
20. As a user, I want a file to be re-checked immediately before it is moved, so that a file that started changing after planning is skipped.
21. As a user, I want the settle timing and the list of partial-download suffixes to be configurable, so that I can tune them for my browser.
22. As a user, I want a file whose move would cross to a different disk skipped with a clear reason, so that Foldaway never has to copy and delete.
23. As a user, I want every move recorded with its original path, destination path, rule, run, and time, so that nothing happens without a trace.
24. As a user, I want the record of a move saved before the file is touched, so that a crash can never leave a move unrecorded.
25. As a user, I want `undo` to put the files of my last sort run back, including a run that was interrupted, so that I can recover from a wrong rule or a crash.
26. As a user, I want to undo a specific earlier run by number, so that I am not limited to the last one.
27. As a user, I want undo to skip any file whose identity no longer matches what was moved, or whose original path is now taken, so that undo never overwrites or reverses my newer work.
28. As a user, I want undo to carry on after a skip and report every skip, so that one problem does not block the rest.
29. As a user, I want undo to be recorded as its own run, so that history shows what undo did.
30. As a user, I want recovery to run first in every command that changes files, so that I never start new work on top of an unfinished run.
31. As a user, I want a move that was only planned, whose file is still at the original path and unchanged, to be marked failed as interrupted and planned again by the next scan, so that nothing is retried blindly under changed rules.
32. As a user, I want a planned move whose file is already at the destination and unchanged to be marked done, so that nothing is moved twice.
33. As a user, I want any move whose outcome cannot be determined to be marked needs-review with nothing changed, so that Foldaway never guesses with my files.
34. As a user, I want `review` to list moves that need review and let me mark one resolved without touching files, so that I can close it after dealing with it myself.
35. As a user, I want `search` to find a file by its current or original name or path, normalized so that accented names match, so that I can find it after it was moved.
36. As a user, I want search results to show current path, original path, rule, and run, and to say that they reflect what Foldaway last saw, so that I am not misled after I move files myself.
37. As a user, I want `why` to tell me which rule moved a file or why it was left alone, so that I can trust or fix a rule.
38. As a user, I want a `watch` command that sorts new files as they arrive, so that I do not have to run the sorter by hand.
39. As a user, I want `watch` to do a full scan when it starts, so that files that arrived while it was off are handled.
40. As a user, I want `watch` to leave an unsettled file alone and look at it again on a timer, so that a download that finishes without any further file event is still sorted.
41. As a user, I want `watch` to fall back to a full scan whenever the system reports dropped events or untrustworthy history, so that nothing is missed silently.
42. As a user, I want a clear message when macOS denies access to a folder, so that I am not told "nothing to do" when it could not look.
43. As a user, I want one failing file to be reported and skipped, so that a single bad file never stops the whole run.
44. As a user, I want a command that would change files to refuse to start, with a message, while another such command (including `watch`) is running, so that two runs cannot collide and I know to stop `watch` before undoing.
45. As a developer, I want the whole program testable against a temporary Downloads folder and database, so that behaviour is verified end to end without touching real files.
46. As a developer, I want a fake folder watcher, so that watch behaviour can be tested without real, flaky file events.
47. As a developer, I want a test build in which the file system can stop the program after any chosen change, or alter a file at a chosen moment, so that every crash point and race has a test.
48. As a developer, I want sanitizer builds in continuous integration from the start, so that memory errors are caught early.
50. As a Mac user, I want to install it with `brew install`, so that I do not have to build it from source.
51. As a user, I want to start the watcher as a background service with `brew services`, so that I can leave it running after I log in.
52. As a developer, I want a benchmark on a large folder comparing catch-up by saved position against a full scan, with a decision rule fixed in advance, so that the watcher design is justified by numbers.

## Implementation Decisions

- **Language and build:** C++20, object-oriented, CMake. Dependencies (TOML parser, command-line parser, test framework) are fetched by CMake pinned to exact commits. SQLite is bundled as source at a version at or past the 2026 WAL-reset fix; at startup the program verifies full-text search is available and refuses to run otherwise.
- **Locations:** rules at `~/.config/foldaway/rules.toml`; the database under `~/Library/Application Support/Foldaway/`.
- **Modules:**
  - **Cli:** parses commands and prints results.
  - **Config:** sources and rules from TOML.
  - **Planner:** deep module. Lists files directly inside a source, applies the readiness policy (settled or not), applies the rules, names collision candidates, and returns a Plan of decisions with reasons. Takes the file system and the clock as inputs.
  - **RuleEngine:** pure function inside Planner (file details in, destination or skip reason out); never touches files; tested directly with hand-written cases.
  - **Mover:** deep module and the only one that changes files. Owns the whole move protocol (save intent, re-check source, exclusive rename, mark done) for sort runs, undo runs, and recovery.
  - **Journal:** Runs and Moves, including identity and states, used by Mover.
  - **Index:** search over current and original paths.
  - **Database:** the only module that talks to SQLite; schema, ordered migrations, prepared statements, transactions; also holds the saved watcher position.
  - **Filesystem:** a real seam. One adapter talks to the real disk; a test adapter wraps it and can stop the program after the Nth change or alter a file at a chosen moment. Exists only in test builds, selected at compile time, never by an environment variable in the shipped program.
  - **Watcher:** a real seam. FSEventsWatcher for the system, FakeWatcher for tests.
  - A hashing module exists only if the `dupes` stretch goal is built.
- **Move protocol (ADR 0001):** save all of a run's Moves as planned in one transaction; for each, re-check the source, exclusive-rename, then mark done in small batched transactions. Recovery handles every interruption point.
- **File identity:** volume, inode, size, and modified time to the nanosecond, recorded when a Move is planned and compared by Recovery and Undo.
- **Recovery rules:** a planned Move with the file at the original path and identity matching becomes failed (interrupted before move) and is planned again by the next scan; with the file at the destination and identity matching it becomes done; anything else becomes needs-review and nothing is touched. Recovery runs first in `run`, `undo`, and `watch`.
- **Runs:** a Run has a kind (sort or undo) and a state (running, finished, interrupted). "The last sort run" means the most recent sort Run of any state that has done Moves. Dry runs are not Runs.
- **Undo:** creates a new Run of kind undo with reverse Moves through the same protocol; the original Moves are marked undone once the reverse Move is done. Skips files whose identity changed or whose original path is taken, continues, reports. Undoing an undo is not supported in version 1; created destination folders are left in place.
- **Same-disk only (ADR 0002):** a move that would cross disks, including when the system's rename reports a different-disk error, is skipped with a reason.
- **Schema:** Runs (kind, state, time, counts); Moves (run, original path, destination path, rule name and a frozen copy of the rule, identity at planning, state: planned, done, failed, needs-review, undone, resolved; timestamps; reason); observed files (path, name, size, modified time, last seen); a full-text index over normalized (NFC) current and original names and paths; the saved watcher position (volume identity and last processed event); schema version in the database's user-version with ordered transactional migrations and rejection of a future version. The journal uses full synchronous mode.
- **Rule file:** TOML, named rules, first match wins. Predicates: extension, name glob, size, age since modified date. Destinations must be absolute or start with `~/` and must not contain `..`. Validated by `rules check`.
- **Readiness:** skip partial-download suffixes and the contents of a `.download` folder; require equal size and modified time on two checks about three seconds apart and again just before moving. Values configurable. A heuristic, documented as one.
- **Watcher:** FSEvents on a dispatch queue, file-level events, coalesced; callbacks only enqueue paths and a single worker hands them to the Planner. Always starts the watcher, then does a full scan, queues changes during the scan, and serializes work. Unsettled files are re-checked on a timer because no further event arrives when a file stops changing. Dropped, root-changed, or wrapped-ID conditions force a full scan. Destination folders are excluded from events.
- **Saved position (stretch experiment):** the watcher may persist its event position only after the matching state is committed and only past files that are settled and handled. Decision rule fixed in advance: replay ships only if it is at least five times faster than a full scan at 100,000 files; otherwise the full scan stays and the measurement is published as the result.
- **Permissions:** access denied on a source is reported with the path and where to fix it in System Settings; never reported as an empty folder.
- **Concurrency:** a lock allows one file-changing command at a time; others refuse to start with a message. Read-only commands (`search`, `why`, `review` listing) work while `watch` runs.
- **Search:** filename and path search, current and original, NFC-normalized; user input is quoted so it is plain text; the default word-based tokenizer; document contents are not indexed; results state they reflect what Foldaway last saw.
- **Positioning (ADR 0003):** the differentiators are the predicted-then-recorded moves, crash recovery, search by old path, and an unattended watcher that does not lose files, each demonstrated by tests; no AI, no unmeasured speed claims.

## Testing Decisions

- A good test exercises external behaviour only: given a temporary folder with files, a rule file, and a fresh database, run a command and assert on the resulting folder layout, printed output, and database-visible results (through search, `why`, `review`, and undo), never on internal classes or call order.
- **Seam 1 (primary):** the whole program through the command-line entry point, on temporary folders and a temporary database, run as a separate process where a crash is involved. Rule-matching cases are direct unit tests of RuleEngine inputs and outputs, hand-written by the developer for learning, as part of this seam's suite.
- **Seam 2 (Filesystem):** the test adapter stops the process after the Nth change (after planned records saved, after the rename, after done, during undo), or alters a file between planning and moving; the test then restarts and asserts on recovery. This simulates the program stopping, not power loss.
- **Seam 3 (Watcher):** FakeWatcher feeds scripted events, including dropped-event, history-invalid, and a file that stops changing with no further event.
- Scenarios that must exist: name clash, including different letter case; partial download that becomes complete; file edited between planning and move; file edited between a dry run and the real run; occupied original path during undo; repeat undo; different-disk target using a small disk image made with the system's disk-image tool, skipped with a visible notice when unavailable; unreadable source folder with the message checked; source or destination removed mid-run; one corrupt or unreadable file among many; two commands at once; undo of an interrupted run; accented file names in search.
- Privacy-permission denial cannot be tested in continuous integration; it is checked by hand once and recorded.
- Continuous integration on macOS builds and runs everything with AddressSanitizer and UndefinedBehaviorSanitizer from the first milestone.
- Prior art: none in this repo (it is new). The learning material in the repo's learn workspace describes the crash-point scenarios.

## Out of Scope

- Content-based renaming (version 2, off by default), AI or model-based sorting, reading file contents for rules, indexing document contents.
- Cross-disk moves; copying and keeping the source.
- Recursive sorting of subfolders.
- Deleting, overwriting, or hard-linking duplicates; duplicate finding itself is a stretch goal that only reports.
- Windows and Linux, a graphical interface, a menu-bar app (a possible v2 idea), a graphical installer, undoing an undo. (A Homebrew install and a `brew services` recipe are in scope.)
- Power-loss durability guarantees; protection against another program racing the same file.
- Integrations (Spotlight, Shortcuts, Raycast, a protocol server for AI tools).

## Further Notes

- Settled design record: `GLOSSARY.md`, `docs/adr/0001` to `0003`, `docs/research/SYNTHESIS.md` and the four research files it summarises. Hour figures are research-agent estimates, not measurements.
- Milestones as tracer bullets (ADR 0004): M1 rules and predicted dry run; M2 journaled move and undo; M3 crash recovery; M4 `watch` (fake watcher, then real FSEvents); M5 `why`, `review`, `search`; M6 Homebrew tap, `brew services` recipe, README. M1 to M6 are the shippable product, in about 60 hours. After M2, show `run --dry-run` and `undo` to 2-3 terminal Mac users before building `watch`. Stretch: the saved-position experiment, `dupes`, shell completion. Re-estimate the remaining hours after M3, since M2 is the most under-estimated.
- The project was first called Stowaway, which clashes with a well-known penetration-testing proxy; it was renamed Foldaway (ADR 0004). License: MIT.
- Stretch goals, cut first: the saved-position experiment, `dupes` (report only), shell completion, pattern-based rename rules.
- Teaching: the developer writes the rule matcher, the SQL, and the tests by hand; the watcher plumbing is built together with explanation. A short lesson precedes each milestone. Tickets must not be derived from a learning-only goal.
