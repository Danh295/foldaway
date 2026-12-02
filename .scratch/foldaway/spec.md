Status: ready-for-agent

# Foldaway: tidies your Downloads once you're done with them

Headline (ADR 0005): foldaway tidies your Downloads once you're done with them, shows you what it moved, and puts anything back. Audience: terminal-comfortable Mac users, first developers and CS students (ADR 0004, 0005). Budget: 1-2 months, Claude writes all the code. Where it differs from other tools: `docs/research/06-differentiation.md` and `docs/research/07-friction-and-ux.md`. Decisions behind this spec: `GLOSSARY.md`, `docs/adr/0001` to `0006`.

## Problem Statement

A person's Downloads folder fills up and they never get round to sorting it. Existing sorters move files, but people quit them for three reasons: rules fail silently, rules cost time to write and keep up, and people do not trust a tool that moves files in the background. They want a tool that tidies by itself, only touches files they are finished with, tells them what it did, and puts anything back.

## Solution

Foldaway is a macOS command-line tool. Rules in a small TOML file say which files go to which destination folders. Foldaway moves only **idle files**: files whose latest added, changed or (if macOS knows) last-opened time is at least the idle time ago (24 hours by default). A 30-minute `brew services` timer runs `foldaway run`, which never asks a question. Each Run that moves files leaves a **Receipt**: what moved and where, what was left alone and why, and how to undo it. `undo` reverses a Run. `fix <file>` repairs one move and may add a **Learned rule** kept in the database. `foldaway start` does first-time setup. If the program stops mid-run, the next run works out what happened and finishes the record or flags it for a person. Foldaway never deletes and never overwrites.

## Commands

- `start`: first-time setup. Creates the default rules file if none exists, prints a dry-run summary, asks one y/N question about the **Backlog**, and ends by printing `brew services start foldaway` (foldaway never edits launchd itself). Tells the user a Downloads permission prompt will appear once.
- `run [--dry-run] [--backlog] [--scheduled]`: tidy the Source folders now. Never prompts, except that `--backlog` asks the Backlog question again. `--scheduled` is passed only by the Homebrew service (hidden from help): with the lock held it exits 0 silently, while a manual `run` prints a message and exits non-zero. With `--dry-run` it prints the Plan and changes nothing, including the database. A `run` that moves nothing leaves no record.
- `log [--full]`: list Receipts, newest first. A Receipt groups what moved; `--full` lists every file.
- `undo [--run N]`: reverse the last Run that moved files, or Run N.
- `fix <file>`: repair one move. Asks where the file should have gone and, only if no hand-written Rule covers that extension, whether to add a Learned rule "from now on". Prompts need a terminal; without one it prints a clean error.
- `status`: whether the timer is running, the last Run, the last error and when it happened (for example a denied permission), and moves that need review.
- `unsorted`: list files no Rule matches.
- `why <path or name>`: which Rule (or Learned rule) moved a file, or why it was left alone.
- `review resolve <id>`: mark a needs-review Move resolved without touching any file.
- `rules check`: validate the rules file.
- `rules learned`: list Learned rules with numeric ids; `rules learned off <id>` and `rules learned on <id>` switch one.
- Stretch: `search <text>` (search history by current or earlier path), `watch`, `dupes`.

## User Stories

### Rules

1. As a user, I want to write my sorting rules in a plain text file, so that I control where my files go.
2. As a user, I want a sensible default rules file created for me, so that I can start without writing anything.
3. As a user, I want each rule to have a name, so that Receipts and `why` say which rule acted.
4. As a user, I want the first matching rule in file order to win, so that behaviour is predictable.
5. As a user, I want to match files by extension, name pattern (glob) and size, so that I can express common sorting habits.
6. As a user, I want `rules check` to validate my rules file, report every mistake with its line, and reject unknown fields (including the removed `min_age_days`), so that typos are found before anything moves.
7. As a user, I want `rules check` to reject destinations that are not absolute or do not start with `~/`, or that contain `..`, so that a rule cannot send files somewhere unintended.
8. As a user, I want missing destination folders created automatically and never removed, so that I do not set up folders by hand and nothing is ever deleted.
9. As a user, I want to name one or more Source folders, defaulting to Downloads, so that I choose what is tidied.
10. As a user, I want only files directly inside a Source folder considered, so that my folder structure is left alone.
11. As a user, I want directories, symbolic links and app bundles skipped with a stated reason, so that nothing surprising moves.
12. As a user, I want destination folders inside a Source folder never re-sorted, so that files do not loop.

### Idle files

13. As a user, I want only idle files moved, so that foldaway never takes a file I am still using.
14. As a user, I want a file's idle time to be the latest of when it was added, last changed and (if macOS knows) last opened, so that a file I opened yesterday is not moved today. A missing last-opened date is not an error; added and changed decide.
15. As a user, I want to set an idle time for all rules with a top-level `idle_hours` and override it per rule with the rule's own `idle_hours` (rule, then top level, then 24; whole hours, not negative, 0 meaning as soon as the file is settled), so that installers can wait a week and screenshots a day.
16. As a user, I want the idle check to happen after a rule matches, so that a matching file that is not idle yet waits for its rule and does not fall through to a later rule. The Receipt and `why` say "not idle yet" with the time left.
17. As a user, I want a Learned rule to use the top-level idle time, so that there is one place to change it.

### Readiness

18. As a user, I want files that are still downloading left alone, so that I never get half a file. A file is unfinished if its name ends in `.crdownload`, `.download`, `.part`, `.partial` or `.tmp`, or is a hidden `.com.<vendor>.<Browser>.*` file (as Brave writes). The list lives in one place in the code.
19. As a user, I want equal size and modified time on two checks a few seconds apart, and again just before the move, even when `idle_hours` is 0, so that a download written under its final name and paused is not moved. A heuristic, documented as one. As a user, I want a file re-checked just before it moves, so that one that started changing after planning is skipped.
20. As a user, I want the quarantine-attribute change not to be trusted as a "finished" signal, so that a guess does not decide whether a file moves (idle time covers misses).
21. As a user, I want a file whose move would cross to a different disk skipped with a clear reason, so that foldaway never copies and deletes.
22. As a user, I want a name clash resolved by adding a counter (`name (2).pdf`), found by the move itself refusing to overwrite, so that no file is overwritten even on a case-insensitive disk.

### Plan, dry run and Receipt

23. As a user, I want a dry run that prints each file, the rule that matched and the predicted destination, so that I can check before anything moves.
24. As a user, I want the dry run to state why a file would be left alone (still downloading, not idle yet, no matching rule, wrong kind of item, different disk, no permission), so that I understand every non-move.
25. As a user, I want the dry run to change nothing on disk and nothing in the database, so that previewing is always safe and never counts as a Run.
26. As a user, I want the real run to plan again from the current state, so that a stale preview never misleads me.
27. As a user, I want every Run that moves files to leave a Receipt (what moved and where, what was left alone and why, how to undo it), so that I can see what happened without looking. Skip reasons are saved with the Run as a count per reason plus a few example names, because a rescan later cannot recover them. A Run that moves nothing saves nothing.
28. As a user, I want `log` to show Receipts grouped so that 200 files stay short, and `log --full` to list every file.
29. As a user, I want a best-effort notification with only a count after a Run that moved files, so that I know it happened; `status` and `log` stay the source of truth and nothing depends on a notification being seen.
30. As a user, I want `unsorted` to list files no rule matches, so that I can add a rule or leave them.

### Journal, undo and recovery

31. As a user, I want every move recorded with its original path, destination path, rule, Run and time, saved before the file is touched, so that a crash can never leave a move unrecorded.
32. As a user, I want `undo` to put back the files of the most recent sort or fix Run that has Moves still to undo (never an undo Run, so a second `undo` reaches the one before), including an interrupted one, so that I can recover from a wrong rule or a crash.
33. As a user, I want to undo a specific earlier Run by number.
34. As a user, I want undo to skip any file whose identity no longer matches or whose original path is now taken, carry on, and report every skip, so that undo never overwrites my newer work and one problem does not block the rest.
35. As a user, I want undo recorded as its own Run, so that history shows what undo did.
36. As a user, I want recovery to run first in every command that changes files, so that new work never starts on top of an unfinished Run.
37. As a user, I want a Move that was only planned, with the file still at its original path and unchanged, marked failed as interrupted and planned again by the next scan; one whose file is already at the destination and unchanged marked done; and anything else marked needs-review with nothing changed, so that foldaway never guesses with my files.
38. As a user, I want `status` to list needs-review Moves and `review resolve <id>` to close one without touching files.

### fix and Learned rules

39. As a user, I want `fix <file>` to move one file to where I say, recorded as its own Run with a Receipt, so that a wrong move is repaired and undoable.
40. As a user, I want `fix` to work on a file foldaway moved and on one still in a Source folder, and to refuse (recording nothing) a file someone else moved.
41. As a user, I want `fix` to offer "from now on" only for an extension no hand-written rule covers, and otherwise say "Your rules.toml sends .pdf to PDFs. Edit it to change that.", so that a Learned rule that could never fire is never created. A file with no extension is moved with no question.
42. As a user, I want a Learned rule kept in the database, never in my rules file, losing ties to my own rules and able to be turned off, so that my hand-written rules stay the only thing I maintain.
43. As a user, I want the Learned rule to stay after I `undo` the `fix` Run, with one printed line naming it and the exact `foldaway rules learned off <id>` command, because undo reverses file moves and never my rules. Undoing a `fix` Run returns the file to where foldaway first found it, so a later Run may move it again. A `fix` Move therefore records two paths: where the file actually was before the fix (for recovery) and where undo should put it.

### Setup, Backlog and the timer

44. As a user, I want `foldaway start` to show a dry-run summary and ask once whether to tidy the Backlog (idle files already there) or leave them alone for good, so that first use is safe. Answering No saves a cutoff time in the database; files that were already idle at the cutoff (added before it, and idle then by their matching Rule's idle time, counting only dates at or before the cutoff) are never moved. Files not yet idle at the cutoff are tidied once idle, and new arrivals are unaffected.
45. As a user, I want `run --backlog` to ask that question again later; Yes clears the cutoff.
46. As a Mac user, I want to install it with `brew install` and start it with `brew services start foldaway`, running `foldaway run --scheduled` every 30 minutes, so that it keeps working after I log in. The service uses the `opt/` path so upgrades keep the same path.
47. As a user, I want one lock to allow one file-changing command at a time, with scheduled runs skipping quietly when it is taken and other commands refusing with a message, so that two Runs never collide.
48. As a user, I want a denied folder permission recorded as an error (not reported as an empty folder) and shown by `status` with the time and a try-this message (run `foldaway run` once in a terminal, or grant access in System Settings), so that I know why nothing moves. Nothing moves in that case.
49. As a user, I want one failing file reported and skipped, so that a single bad file never stops the whole run.
50. As a user, I want "1 file", not "1 files".

### Developer stories

51. As a developer, I want the whole program testable against a temporary Downloads folder, rules file and database (the harness sets `HOME`), so that behaviour is verified end to end without touching real files.
52. As a developer, I want a test build in which the file system can stop the program after any chosen change or alter a file at a chosen moment, so that every crash point and race has a test.
53. As a developer, I want sanitizer builds in continuous integration from the start.
54. As a developer, I want a clock the Planner takes as an input, so that idle time can be tested without waiting.

## Implementation Decisions

- **Language and build:** C++20, object-oriented, CMake. Dependencies (TOML parser, command-line parser, test framework) fetched by CMake at pinned revisions. SQLite bundled as source; at startup the program refuses to run if a needed feature is missing.
- **Locations:** rules at `~/.config/foldaway/rules.toml`; database under `~/Library/Application Support/Foldaway/`.
- **Modules:**
  - **Cli:** parses commands and prints results.
  - **Config:** Source folders, top-level `idle_hours` and rules from TOML (built in ticket 02; `idle_hours` replaced `min_age_days`).
  - **Planner:** deep module. Lists files directly inside a Source folder, checks readiness, asks the RuleEngine for the matching rule, then checks idle time for that rule, names collision candidates, and returns a Plan of decisions with reasons. Takes the file system and the clock as inputs.
  - **RuleEngine:** pure function (file name and size plus rules in, matching rule out). It never touches files, never looks at dates and never reads the clock (built, ticket 02).
  - **Mover:** the only module that changes files. Owns the whole move protocol (save intent, re-check source, exclusive rename, mark done) for sort Runs, undo Runs, `fix` Runs and recovery.
  - **Journal:** Runs and Moves, including identity and states.
  - **Receipt:** builds the Receipt and `log` output from the Journal.
  - **Database:** the only module that talks to SQLite; schema, ordered migrations, prepared statements, transactions; also holds Learned rules and the last error.
  - **Filesystem:** a real seam: a real adapter and, in test builds only, a fault-injecting adapter that can stop the program after the Nth change or alter a file at a chosen moment. Chosen at compile time, never by an environment variable in the shipped program.
  - **Lock:** one file-changing command at a time.
  - **Watcher (stretch):** FSEventsWatcher and FakeWatcher.
- **Idle time (ADR 0005, 0006):** the file's added time comes from `getattrlist` (`ATTR_CMN_ADDEDTIME`; works from a plain C binary and survives `cp -p` and `mv`); last-opened from Spotlight's `kMDItemLastUsedDate` when present. A value of added time is the download start, not the finish, which is harmless for a 24-hour rule. Scanning 1,000 files costs about 15 ms, so a 30-minute timer is cheap. Only one file in one app has been seen with a last-opened date, so output never claims last-opened was used when it was unknown.
  On a disk that records no added date (exFAT, a network share), the file's status-change time (ctime) stands in for it, because a copy or move into the folder sets it to the arrival time.
- **Move protocol (ADR 0001):** save all of a Run's Moves as planned in one transaction; for each, re-check the source, exclusive-rename, then mark done in small batched transactions. Recovery handles every interruption point.
- **File identity:** volume, inode, size and modified time to the nanosecond, recorded when a Move is planned and compared by Recovery and Undo.
- **Runs:** a Run has a kind (sort, undo or fix) and a state (running, finished, interrupted). "The last Run" means the most recent Run of any state with done Moves. Dry runs and passes that move nothing are not Runs.
- **Undo:** a new Run with reverse Moves through the same protocol; original Moves become undone once the reverse Move is done. Undoing an undo is not supported in v0.1; created destination folders are left in place.
- **Same-disk only (ADR 0002):** a move that would cross disks is skipped with a reason.
- **Schema:** Runs; Moves (run, original and destination path, rule name and a frozen copy of the rule, identity at planning, state, timestamps, reason); Learned rules (id, extension, destination, enabled, created by which Run); per-Run skip counts (reason, count, example names); the Backlog cutoff time; last error and its time; schema version in the database's user-version with ordered transactional migrations and rejection of a future version. Full synchronous journal.
- **Rules file:** TOML, named rules, first match wins. Conditions: extension, name glob, size. Settings: top-level `idle_hours` (default 24) and per-rule `idle_hours`. Destinations absolute or starting with `~/`, no `..`. Validated by `rules check`.
- **Learned rules:** lose ties to hand-written rules, so they only cover extensions no hand-written rule covers; they use the top-level idle time.
- **Notifications:** `osascript` banner, count only, best effort. It showed from Terminal and from launchd; which app name it is attributed to is not verified, and Focus mode was not tested.
- **Permissions (from the prototype):** a LaunchAgent on an unbundled binary can read `~/Downloads`, and a prompt appeared once. A reset or denied grant gives EPERM with no prompt. Not verified: how to restore the grant for an unbundled binary and whether a real Homebrew upgrade keeps it. A manual check on a real `brew services` install is part of the timer ticket before v0.1.
- **Concurrency:** one lock; read-only commands (`log`, `status`, `unsorted`, `why`) work while a Run is going.
- **Positioning (ADR 0003, 0005):** the differentiators are visibility (Receipt), reversibility (`undo`, `fix`) and moving only idle files, each shown by tests; no AI, no unmeasured speed claims.

## Testing Decisions

- A good test exercises external behaviour only: a temporary folder with files, a rules file and a fresh database; run a command (as a separate process, through `tests/harness.hpp`) and assert on folder layout, output and results visible through `log`, `why`, `status` and `undo`. Never on internal classes or call order.
- **RuleEngine:** direct unit tests, plain values in and answer out (exists).
- **Planner idle logic:** unit tests with a fixed clock and made-up dates (added, changed, last opened missing and present, per-rule and top-level `idle_hours`, rule-matches-but-not-idle waits).
- **Filesystem seam:** the fault-injecting adapter stops the process after the Nth change (after intent saved, after rename, after done, during undo) or alters a file between planning and moving; the test restarts and checks recovery. This simulates the program stopping, not power loss.
- Scenarios that must exist: name clash including different letter case; unfinished download names (`.crdownload`, `.download`, `.part`, `.partial`, `.tmp`, hidden `.com.<vendor>.<Browser>.*`) that later become complete; file edited between planning and move; file edited between a dry run and the real run; occupied original path during undo; repeat undo; different-disk target using a small disk image, skipped with a visible notice when unavailable; unreadable Source folder with the message checked; one unreadable file among many; two commands at once; undo of an interrupted Run; `fix` on each case (own move, still in a Source folder, moved by someone else, no extension, extension covered by a hand-written rule); learned rule kept after undo of its `fix` Run; Backlog yes and no; `run` that moves nothing leaves no Run; "1 file" wording.
- Permission denial and notification banners cannot be tested in continuous integration; they are checked by hand once and recorded.
- Continuous integration on macOS builds and runs everything with AddressSanitizer and UndefinedBehaviorSanitizer.
- Prior art: `tests/harness.hpp`, `tests/rule_engine_test.cpp`, `tests/rules_check_test.cpp`.

## Out of Scope

- Content-based renaming, AI or model-based sorting, reading file contents for rules, indexing document contents.
- Cross-disk moves; copying and keeping the source.
- Recursive sorting of subfolders.
- Deleting, overwriting or hard-linking duplicates.
- Windows and Linux, a graphical interface, a graphical installer, undoing an undo.
- Power-loss durability guarantees; protection against another program racing the same file.
- Integrations (Spotlight, Shortcuts, Raycast, a protocol server for AI tools).
- Approval inbox (a prompt per file); rejected in ADR 0005.
- Stretch only, not in v0.1: `watch` with a fake watcher and FSEvents, saved position, search by old path, menu-bar app, `dupes`, shell completion.

## Further Notes

- Milestones (CLAUDE.md): M1 rules, dry run, idle check; M2 journaled move, undo, Receipt and `log`, lock (the throwaway prototype of Receipt, `fix`, notification and last-opened data is done); M3 crash recovery, `start` and Backlog, `status`, notifications, `fix` and Learned rules, `unsorted`, `why`, Homebrew tap with the service timer (v0.1); M4 2-3 real users, fixes, README and demo.
- Tickets 01 (walking skeleton) and 02 (rules file, `rules check`, RuleEngine) are built. Tickets 03-18 predate ADR 0005 and are rewritten from this spec.
- The prototype is on branch `prototype/feel-and-os` (never merged, kept as a primary source). Its results, including a re-check that reversed the first verdict on last-opened, are in `docs/research/09-prototype-verdict.md`. Section 1's "Design change" there is superseded by ADR 0006.
- Budget 1-2 months. The project was first called Stowaway, then Tidemark; MIT license.
- The `review` command is kept small (resolve only) because recovery needs a person's way out for needs-review Moves. Whether it stays a separate command or folds into `status` is open for the tickets.
