# 08: Undo

**What to build:** A user runs `foldaway undo` and the files of the most recent sort or fix Run go back where they were.

**Blocked by:** 07 Receipt and `log`

**Status:** ready-for-agent

- [ ] `undo` picks the most recent sort or fix Run that still has Moves to undo, never an undo Run, so a second `undo` reaches the one before; interrupted Runs count.
- [ ] `undo --run N` undoes a specific Run.
- [ ] Undo is its own Run of kind undo with reverse Moves through the same move protocol; the original Moves become undone once the reverse Move is done.
- [ ] A file whose identity changed, or whose original path is taken, is skipped; undo carries on and reports every skip.
- [ ] Undoing an undo is not supported; created destination folders are left in place.
- [ ] Tests cover a normal undo, an occupied original path, a changed file, a repeat undo, and a bare `undo` twice in a row.
