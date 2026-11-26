# 07: Receipt and `log`

**What to build:** Every Run that moves files leaves a Receipt: what moved and where, what was left alone and why, and how to undo it. `log` lists Receipts and `log --full` lists every file.

**Blocked by:** 06 Journaled move

**Status:** ready-for-agent

- [ ] Skip reasons are saved with the Run as a count per reason plus a few example names, because a rescan cannot recover them later; a Run that moves nothing saves nothing.
- [ ] Moves are grouped so 200 files stay short, with "+N more"; `--full` lists everything.
- [ ] After a Run that moved files, a best-effort count-only notification is shown; `log` is the source of truth and nothing depends on the banner being seen.
- [ ] The Receipt names the rule behind each group and prints the exact `undo` command.
- [ ] Tests check Receipt wording and grouping at 8 and 200 files; the banner is checked by hand once and recorded.
