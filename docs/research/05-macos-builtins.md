# Tidemark vs the file features built into macOS

Date: 2026-11-09. Question: macOS already has Smart Folders and similar tools, so is Tidemark still worth building?
Method: three Haiku agents, one per feature, using Apple's own pages only. **Caveat:** I re-opened only the Shortcuts
macOS 26 page myself. Every other fact is "reported by the agent". Items the agents could not confirm on an Apple page
stay marked UNVERIFIED. Statements marked *(judgement)* are mine, not Apple's.

## What each built-in does (facts)

- **Smart Folders** are saved Spotlight searches. A Smart Folder "contains a list of files that have something in
  common" and "is updated automatically" [S1]. A saved Finder search becomes one [S2]. Apple only describes a list of
  matches, so "it never moves files" is an inference. Spotlight's path attribute can be read but "can't be used in a
  query" [S4], and no page describes any record of earlier paths.
- **Stacks and Sort By.** Desktop Stacks group desktop files by kind, date or tags, and new files are "automatically
  added to the appropriate stack" [T1]. Sort By, Group and Clean Up only change how items are arranged in a window [T2].
  Stacks cover the desktop only; a folder in the Dock is a separate viewing feature [T3]. No page describes rules,
  chosen destinations or moving files. That Stacks never move files is UNVERIFIED.
- **Folder Actions and Automator.** A Folder Action is a script that runs after items are added to a folder [F2]. An
  Automator Folder Action is a workflow that runs with the added files as input [F3]. Moving files by condition is
  something you write into the script yourself [F2]. Apple says to "wait for items to finish writing to disk before
  processing them" and to move processed items out of the folder, or they are processed again [F1]. The developer pages
  are archived, from about 2016 [F1]. Shortcuts can convert most Automator workflows [F4].
- **Closest newer built-in (not researched in depth):** Shortcuts on macOS 26 "now supports personal automations", with
  a Folder trigger, "When files are added to my Documents folder" [F5, checked by me]. Whether it logs, undoes or waits
  for downloads is UNVERIFIED.

## Capability table

| Claim | Smart Folders | Stacks / Sort By | Folder Actions | Tidemark (spec) |
|---|---|---|---|---|
| Moves files by rules | No (inferred) | No | Only if you script it | Yes |
| Explains every move | Nothing is moved | Nothing is moved | No | Yes (`why`, dry run) |
| Undoes a run | Nothing to undo | Nothing to undo | No | Yes |
| Keeps move history | No | No | No | Yes |
| Recovers from a crash | Not applicable | Not applicable | No, you build it | Yes |
| Searches by old path | No [S4] | No | No, the handler only gets new items [F2] | Yes |
| Skips unfinished downloads | UNVERIFIED | Not applicable | No, "wait" is left to you [F1] | Yes |

"No" for Folder Actions means no feature is documented. The Tidemark column is the spec: only `rules check` is built
so far.

## Q1. Where does Tidemark still add value?

*(judgement)* All six claims hold against these three built-ins. Two never move files, and the third leaves every safety
property to a script the user writes. Tidemark's value is the six together: explain, undo, history, crash recovery,
search by old path, and waiting for downloads, each with a test.

They are not the real competitors, though. SYNTHESIS already lists Hazel 6 (rules and undo) and Desktop Janitor (watch,
settle checks, SQLite ledger, undo). A Shortcuts folder trigger also narrows the "simple auto-move" niche for ordinary
users. What stays distinct is the part ADR 0003 already chose: recovery from the intent record, search by old path, and
tested never-overwrite and skip-unfinished behaviour. Lead with that and not with "it moves files by rules".

## Q2. Keep building it?

*(judgement)* **Yes, but only M1 to M4.** The goal is a systems-role portfolio, not market share. The built-ins do not
touch the interview story: why a database cannot make a move atomic, the intent record, File identity, Recovery, and
exclusive rename. Ticket 01 is done and ticket 02's plumbing is built, so the 40-hour budget is mostly intact.

Keep the plan's existing gate: re-estimate after M3, and treat M5 (watch) and M6 as optional. A Shortcuts automation
makes "it watches folders" the least distinct feature. Suggestion for `/plan`: add a short "why not Smart Folders,
Folder Actions or Shortcuts" paragraph to the README ticket (13).

## Q3. Pivot or scrap?

*(judgement)* **Neither.** The overlap found is with tools that display files or run user scripts. It is not with the
systems core that is the point of the project. A pivot would throw away a settled design and two tickets for no gain in
interview value. If you still want to pivot, three C++ systems alternatives:

1. **Crash-safe key-value store** (write-ahead log, crash-point tests): the same durability lessons, in a more
   recognisable "systems" project.
2. **Content-addressed backup tool** (chunking, hashing, dedup, resumable copy): it shows file I/O and recovery under
   failure.
3. **Parallel file search tool** (directory walking, thread pool, benchmarks): it shows concurrency with measurable
   results.

## Not covered

Shortcuts automations (does it log, undo or wait for downloads?) and Hazel were not researched here. Hazel is covered in
`01-prior-art.md`.

## Sources (all Apple)

- S1 https://support.apple.com/guide/mac-help/create-or-change-a-smart-folder-on-mac-mchlp2804/mac
- S2 https://support.apple.com/en-al/guide/mac-help/mh15155/mac
- S3 https://developer.apple.com/library/archive/documentation/Carbon/Conceptual/SpotlightQuery/Concepts/QueryingMetadata.html
- S4 https://developer.apple.com/library/archive/documentation/CoreServices/Reference/MetadataAttributesRef/Reference/CommonAttrs.html
- T1 https://support.apple.com/guide/mac-help/organize-files-on-your-desktop-mh35846/mac
- T2 https://support.apple.com/guide/mac-help/sort-and-arrange-items-in-the-finder-on-mac-mchlp1745/mac
- T3 https://support.apple.com/guide/mac-help/use-folders-in-the-dock-mchl231f08fb/mac
- F1 https://developer.apple.com/library/archive/documentation/LanguagesUtilities/Conceptual/MacAutomationScriptingGuide/WatchFolders.html
- F2 https://developer.apple.com/library/archive/documentation/AppleScript/Conceptual/AppleScriptLangGuide/reference/ASLR_folder_actions.html
- F3 https://support.apple.com/en-gb/guide/automator/aut7cac58839/2.10/mac/12.0
- F4 https://support.apple.com/guide/automator/import-workflows-into-shortcuts-autc12e3fb97/mac
- F5 https://support.apple.com/en-us/125148
