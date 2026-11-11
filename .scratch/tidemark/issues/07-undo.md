# 07: `undo` reverses a run safely

**What to build:** The user runs `undo` and the files of their last sort run go back where they were; `undo --run N` targets a specific run. Undo is a new run of its own using the same protocol. It never overwrites and never reverses the user's newer work.

**Blocked by:** 05 `run` moves files and records every move

**Status:** ready-for-agent

- [ ] Defaults to the most recent sort run of any state that has done Moves; `--run N` selects another.
- [ ] Each reverse Move is saved before it is performed; once the reverse Move is done the original is marked undone.
- [ ] A file whose identity no longer matches, or whose original path is now occupied, is skipped and reported; the rest continue.
- [ ] Repeating `undo` on the same run reverses nothing twice.
- [ ] Undoing an undo run is refused with a clear message.
- [ ] Created destination folders are left in place.
- [ ] End-to-end tests for each skip case; the undo run appears as its own run.
