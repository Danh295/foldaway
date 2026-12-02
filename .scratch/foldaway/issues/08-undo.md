# 08: Undo

**What to build:** A user runs `foldaway undo` and the files of the most recent sort or fix Run go back where they were.

**Blocked by:** 07 Receipt and `log`

**Status:** done

- [x] `undo` picks the most recent sort or fix Run that still has Moves to undo, never an undo Run, so a second `undo` reaches the one before; interrupted Runs count.
- [x] `undo --run N` undoes a specific Run.
- [x] Undo is its own Run of kind undo with reverse Moves through the same move protocol; the original Moves become undone once the reverse Move is done.
- [x] A file whose identity changed, or whose original path is taken, is skipped; undo carries on and reports every skip.
- [x] Undoing an undo is not supported; created destination folders are left in place.
- [x] Tests cover a normal undo, an occupied original path, a changed file, a repeat undo, and a bare `undo` twice in a row.
- [x] From the ticket 09 review (user decided): a rename that fails with an error outside a known-safe list (EEXIST, EXDEV, ENOTSUP, EPERM, EACCES, ENOENT, ENAMETOOLONG), such as an I/O or timeout error on a network drive, is marked needs-review instead of failed, because the file may really have moved. Covers the Mover, undo and the later recovery.
- [x] `foldaway undo --run N` is the exact command `run` and `log` already print (ticket 07), so it must work as printed; the ticket must land before any release.

## Outcome (2026-12-01)

Merged into local main with tickets 07 and 09, 258/258 tests pass with sanitizers on a clean build. /code-review medium ran (Codex retired). User decisions: rename errors raised before anything is touched (the original safe list plus EOPNOTSUPP, EROFS, ENOTDIR, EISDIR, EINVAL, ELOOP, EMLINK) mark a Move failed; EIO, ETIMEDOUT and anything unknown mark it needs-review; after undo, `log` still lists undone Moves marked "put back by Run M"; `undo` exits 1 when anything was left where it is; `run` exits 1 when any Move needs review (scheduled runs exit 0); a missing original folder is never recreated. Undo's schema columns are migration 4 (after 09's migration 3): any database made by running the pre-merge ticket 08 branch by hand must be deleted.
