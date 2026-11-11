# Where the point of difference is

Date: 2026-11-11. Consolidates `01`-`05` with two more rounds of Haiku-agent research: OS built-ins on Windows, Linux and
macOS Shortcuts, and crash-recovery claims of eight third-party tools. Facts are "reported by the agent" and cite
primary sources (vendor docs, source code); I did not re-open the URLs. "Not documented" is not proof of absence.
Statements marked *(judgement)* are mine.

## 1. OS built-ins: none gives undo, history, recovery or old-path lookup without a script

| Built-in | Moves files by rules? | Undo a batch | Move history | Interruption recovery | Find by old path |
|---|---|---|---|---|---|
| macOS Smart Folders, Stacks, Sort By | No (display only, inferred) [S1][T1][T2] | n/a | n/a | n/a | No: Spotlight path "can't be used in a query" [S4] |
| macOS Folder Actions / Automator | Only in your script [F2] | No | No | No, you build an error folder [F1] | No [F2] |
| macOS 26 Shortcuts, Folder trigger | A trigger exists [A1]; a "Move File" action is UNVERIFIED | No | No | No | No |
| Windows Storage Sense | No, it only deletes or frees space [W1] | No | No | No | No |
| Windows File Explorer | No | Ctrl+Z, last manual action only [W2] | No | No | No |
| Windows Power Automate Desktop | Yes, you build the flow; has "Move file(s)" [W4] | No | Run records only [W6] | No | No |
| Windows Task Scheduler | Your script; no file-system trigger [W8] | No | Task runs only [W9] | No | No |
| Linux systemd `.path` units | Your script; fires on close-after-write [L1] | No | No | No | No |
| Linux inotify | A kernel API, can drop events [L2] | No | No | No | No |
| GNOME Files, KDE Dolphin | No organiser documented [L3][L4] | Dolphin "Undo Actions" UNVERIFIED | No | No | No |

Apple's own advice for Folder Actions is "wait for items to finish writing to disk before processing them" [F1]: the
built-ins leave download safety to the user too. *(judgement)* The platform tools are building blocks. A user who wants
the whole behaviour has to write it, and almost nobody writes crash recovery.

## 2. Third-party tools: nobody documents restart repair or crash tests

| Tool | Intent before move | Restart recovery | Crash tests | Identity check on undo | Undo survives restart | Search by old path |
|---|---|---|---|---|---|---|
| Hazel 6 | not documented | not documented | not documented | not documented | UNVERIFIED | not documented |
| organize | not documented | not documented | not documented | no undo (open request) [O1] | n/a | not documented |
| Maid | not documented, plain log [M1] | not documented | not documented | no undo | n/a | not documented |
| File Juggler | not documented | not documented | not documented | no undo found | n/a | partial: searchable log, fields not documented [F-J1] |
| Desktop Janitor | no: row written after the move [DJ1] | not documented | not documented | partial: checks destination exists [DJ1] | yes [DJ3] | not documented |
| AI File Sorter | no: undo plan saved after the sort [AF1] | partial: categorisation resume only | not documented | yes: size + mtime [AF2] | yes | yes in code (`source_path`), not in docs [AF4] |
| Sorty | partial: one session-level marker [SO1] | partial: folder restored, no per-file repair | not documented | not documented | yes [SO3] | no [SO4] |
| fileops-hub | yes: a "proposed" line before the move [FH1] | no: an unmatched entry shows as "pending" and nothing reads it [FH1] | ledger format only [FH3] | partial: path checks only [FH2] | yes | not documented |

**Documented by no tool:** (1) reconciling a half-finished move on restart, by checking whether the file is at the old
or the new path; (2) a test that kills the program mid-run; (3) an inode-level file identity check on undo.
Closest: fileops-hub writes the intent but never reads it back, and AI File Sorter checks size and mtime but its code
does not appear to use its `stable_identity` column. Hazel and File Juggler are closed source, so only public pages were
checked.

## 3. What is, and is not, a difference

**Not differences** (everyone has them, per 01 and above): rules, dry run, a basic undo of the last run, watching, and
no-overwrite naming.

**The point of difference** *(judgement, consistent with ADR 0003)*:

> The Downloads sorter you can leave running: it waits for downloads, tells you why it moved each file, and can undo any
> run, even after a crash.

The headline sells the outcome to terminal-comfortable Mac users. Its proof is the part nobody documents:

1. An intent record is written before every move and read back after a crash (Recovery).
2. Undo checks file identity (disk, inode, size, modified time), not just paths, and refuses to overwrite newer work.
3. Tests that kill the program at each crash point and then assert on Recovery.
4. Search by an old name or path, plus `why`, so a moved file can be found and explained.
5. Unfinished downloads are skipped and re-checked on a timer; macOS permission denials are reported, not hidden.

**Who it is for:** people who would otherwise use `organize` or Maid (free CLIs; `organize` has no watch and no undo),
write a Folder Action or Shortcuts script, or pay for Hazel and want something scriptable and auditable. A menu-bar or
GUI front end is not in v1.

## 4. Risks to the claim

- Shortcuts on macOS 26 and a fast-moving AI File Sorter (an upcoming v2.0.0 was discussed on 2026-11-04) can close
  parts of the gap, so state the exact tested behaviour in the README, not "the first safe organizer".
- The proof claims have not been built yet. Until the crash-point tests pass, the README must not claim them.
- Demand for old-path search is the least evidenced claim (see 04). The post-M2 session with real users should test it.

## Sources

Sources keyed S/T/F/A are in `05-macos-builtins.md`; the new ones are below.

- A1 https://support.apple.com/en-us/125148
- W1 https://support.microsoft.com/en-us/windows/manage-drive-space-with-storage-sense-654f6ada-7bfc-45e5-966b-e24aded96ad5
- W2 https://support.microsoft.com/en-us/accessibility/windows/keyboard-shortcuts-in-windows
- W4 https://learn.microsoft.com/en-us/power-automate/desktop-flows/actions-reference/file
- W6 https://learn.microsoft.com/en-us/power-automate/desktop-flows/monitor-desktop-flow-runs
- W8 https://learn.microsoft.com/en-us/windows/win32/taskschd/task-triggers
- W9 https://learn.microsoft.com/en-us/answers/questions/2659556/how-do-i-undisable-history-in-the-task-scheduler (a Q&A answer, not official docs)
- L1 https://www.freedesktop.org/software/systemd/man/latest/systemd.path.html
- L2 https://man7.org/linux/man-pages/man7/inotify.7.html
- L3 https://help.gnome.org/users/gnome-help/stable/files.html
- L4 https://docs.kde.org/stable_kf6/en/dolphin/dolphin/index.html
- O1 https://github.com/tfeldmann/organize/issues/16
- M1 https://github.com/maid/maid/blob/master/README.md
- F-J1 https://www.filejuggler.com/news
- DJ1 https://github.com/electleaf/Desktop-Janitor/blob/main/ledger.py
- DJ3 https://github.com/electleaf/Desktop-Janitor/blob/main/README.md
- AF1 https://github.com/hyperfield/ai-file-sorter/blob/main/README.md
- AF2 https://github.com/hyperfield/ai-file-sorter/blob/main/app/lib/UndoManager.cpp
- AF4 https://github.com/hyperfield/ai-file-sorter/blob/main/app/lib/ReviewHistoryStore.cpp
- SO1 https://github.com/sorty-organizer/Sorty/blob/main/Sources/SortyOrganizer/FolderOrganizer%2BApply.swift
- SO3 https://github.com/sorty-organizer/Sorty/blob/main/Sources/SortyModels/OrganizationHistory.swift
- SO4 https://github.com/sorty-organizer/Sorty/blob/main/Sources/SortyHistoryUI/HistoryView.swift
- FH1 https://github.com/isiraglobal/File-Organiser/blob/main/fileops_hub/ledger.py
- FH2 https://github.com/isiraglobal/File-Organiser/blob/main/fileops_hub/organizer.py
- FH3 https://github.com/isiraglobal/File-Organiser/blob/main/tests/test_ledger.py
