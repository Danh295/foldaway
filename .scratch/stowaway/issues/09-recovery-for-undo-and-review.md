# 09: Recovery for `undo`, and the `review` command

**What to build:** Crashes during an undo run are recovered with the same rules, an interrupted run can be undone, and the user can see and close the moves that need a human with `review`.

**Blocked by:** 07 `undo` reverses a run safely; 08 Recovery after a crashed `run`

**Status:** ready-for-agent

- [ ] Crash tests at each step of an undo run recover correctly; the original Move is never left marked undone while its reverse Move is unfinished.
- [ ] Undo of an interrupted sort run reverses only its done Moves.
- [ ] `review` lists every needs-review Move with original path, destination path, rule, run, and why it could not be decided.
- [ ] `review resolve <id>` marks a Move resolved and touches no file; a test asserts the disk is unchanged.
- [ ] Resolved Moves no longer appear in the list but remain in history.
