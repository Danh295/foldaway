# 07: Receipt and `log`

**What to build:** Every Run that moves files leaves a Receipt: what moved and where, what was left alone and why, and how to undo it. `log` lists Receipts and `log --full` lists every file.

**Blocked by:** 06 Journaled move

**Status:** done (banner hand check pending)

- [x] Skip reasons are saved with the Run as a count per reason plus a few example names, because a rescan cannot recover them later; a Run that moves nothing saves nothing.
- [x] Moves are grouped so 200 files stay short, with "+N more"; `--full` lists everything.
- [x] After a Run that moved files, a best-effort count-only notification is shown; `log` is the source of truth and nothing depends on the banner being seen.
- [x] The Receipt names the rule behind each group and prints the exact `undo` command.
- [ ] Tests check Receipt wording and grouping at 8 and 200 files; the banner is checked by hand once and recorded.

## Outcome (2026-12-01)

Merged into local main, 184/184 tests pass with sanitizers on a clean build. /code-review medium ran twice on the branch (Codex could not run: the user's Codex subscription expired, so from now on /code-review replaces it). Decisions made with the user: `run` and `log` print `foldaway undo --run N` before ticket 08 exists (08 must land before any release); `log` upgrades an old database in place like every command; no WAL mode in this ticket (decide separately); the shared name-escaping helper (ASCII controls, C1 codes, bidi characters) and the `/System/Volumes/Data` firmlink identity check go into ticket 09's follow-up.

Still to do by the user: check the banner by hand. On a real build with `FOLDAWAY_TEST_NOTIFY_FILE` unset and `HOME=$(mktemp -d)`, create `~/Downloads` with one PDF older than 24 hours and a rules file that sends pdf somewhere, then run `foldaway run`. Expect a banner titled "foldaway" saying `Moved 1 file. Run "foldaway log" to see it.` Record the result here.

Banner hand check done 2026-12-03 (main at 9c2f07c, debug build): a real `foldaway run` in a throwaway HOME with `FOLDAWAY_TEST_NOTIFY_FILE` unset moved one PDF, and the user saw a banner titled "foldaway" saying `Moved 1 file. Run "foldaway log" to see it.` Passed. One difference from the steps above: the rules file set `idle_hours = 0` instead of using a PDF older than 24 hours, because idle time counts from the file's date-added time, which can't be set to the past.
