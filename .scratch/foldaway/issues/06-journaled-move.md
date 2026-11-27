# 06: Journaled move

**What to build:** `foldaway run` really moves idle, settled files into their destinations and records every move before touching the file. This is the first slice that changes files and creates the database and the lock.

**Blocked by:** 04 Idle time, 05 Unfinished downloads

**Status:** ready-for-agent

- [ ] The Plan's Moves are saved as planned in one transaction (the intent record), then each is re-checked, exclusively renamed and marked done; a name clash is resolved by the rename refusing to overwrite, giving `name (2).pdf`, also on a case-insensitive disk.
- [ ] Missing destination folders are created and never removed; same-disk only (a different disk is skipped with its reason); nothing is deleted or overwritten.
- [ ] A Move records original and destination path, rule name and a frozen copy of the rule, file identity (volume, inode, size, modified time to the nanosecond), state and times.
- [ ] One lock allows one file-changing command at a time; a second one refuses with a message.
- [ ] A `run` that moves nothing leaves no Run and no record; counts say "1 file".
- [ ] `run` never prompts. The Database is the only module that touches SQLite, with ordered migrations and a schema version in the user-version.
- [ ] Behaviour tests check the resulting folder layout and the database-visible results.
- [ ] Just before each move the Mover re-checks, and skips with a reason if anything changed: the file is still settled (`Planner::still_settled`), the file is still idle (dates read again), the Source folder and the destination are still what the Plan saw.
- [ ] The settle-wait override stays a test-hooks-only CMake define; the shipped binary never reads it.
