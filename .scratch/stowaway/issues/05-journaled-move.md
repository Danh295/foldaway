# 05: `run` moves files and records every move

**What to build:** The user runs `run` and files are moved for real. Every move is recorded before the file is touched, using the move protocol of ADR 0001: all planned Moves of a run are saved in one transaction, each file is re-checked and moved with an exclusive rename that refuses to overwrite, and Moves are marked done in small batches. This ticket introduces the database, the journal, and the Mover.

**Blocked by:** 04 Leave unfinished downloads alone

**Status:** ready-for-agent

- [ ] The database is created at the location in the spec with schema version management; startup verifies full-text search is available and refuses to run otherwise.
- [ ] A Run record (kind sort, state running then finished) and one Move per file exist, each with the rule name, a frozen copy of the rule, the file's identity at planning, original and destination paths, and times.
- [ ] The planned Moves are visible in the database before the first file moves (verified by a test that inspects the database between steps).
- [ ] A name clash, including a clash that differs only in letter case, is resolved by the move itself failing and the next counter name being tried; no existing file is ever replaced.
- [ ] Missing destination folders are created and never removed.
- [ ] Only the Mover changes files; the Planner and RuleEngine never do; a test uses the real Filesystem adapter on a temp folder.
- [ ] End-to-end test: sort a mixed folder, assert the layout, and assert the recorded Moves match.
- [ ] The database for every test lives inside the sandbox (via the harness home-folder override from ticket 02); a test proves nothing is created under the real home folder.
