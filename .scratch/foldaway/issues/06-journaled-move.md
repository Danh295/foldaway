# 06: Journaled move

**What to build:** `foldaway run` really moves idle, settled files into their destinations and records every move before touching the file. This is the first slice that changes files and creates the database and the lock.

**Blocked by:** 04 Idle time, 05 Unfinished downloads

**Status:** done

- [x] The Plan's Moves are saved as planned in one transaction (the intent record), then each is re-checked, exclusively renamed and marked done; a name clash is resolved by the rename refusing to overwrite, giving `name (2).pdf`, also on a case-insensitive disk.
- [x] Missing destination folders are created and never removed; same-disk only (a different disk is skipped with its reason); nothing is deleted or overwritten.
- [x] A Move records original and destination path, rule name and a frozen copy of the rule, file identity (volume, inode, size, modified time to the nanosecond), state and times.
- [x] One lock allows one file-changing command at a time; a second one refuses with a message.
- [x] A `run` that moves nothing leaves no Run and no record; counts say "1 file".
- [x] `run` never prompts. The Database is the only module that touches SQLite, with ordered migrations and a schema version in the user-version.
- [x] Behaviour tests check the resulting folder layout and the database-visible results.
- [x] Just before each move the Mover re-checks, and skips with a reason if anything changed: the file is still settled (`Planner::still_settled`), the file is still idle (dates read again), the Source folder and the destination are still what the Plan saw.
- [x] The settle-wait override stays a test-hooks-only CMake define; the shipped binary never reads it.

## Outcome (2026-11-27)

Merged into local main, 170/170 tests pass with sanitizers on a clean build. Codex and /code-review medium ran for four rounds. Decisions made with the user: destinations at or below foldaway's data folder are refused (Mover and `rules check`, ignoring letter case, following links); race gaps between the last check and the rename are accepted and listed in ticket 09; exit status for a failed Move is decided in ticket 09; a `run` with no rules file refuses and points to `rules check`; the database path comes from HOME; a Run where every Move was refused is deleted. Defaults applied by the orchestrator, consistent with those decisions: a destination link repointed to a folder this Run made is added to ticket 09's race-gap criterion; `PRAGMA fullfsync` is left out (ADR 0001: no power-loss guarantee).
