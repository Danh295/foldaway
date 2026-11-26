# 10: Crash recovery for runs

**What to build:** If the program stops in the middle of a Run, the next command that changes files works out what happened and finishes the record or flags it, before any new work starts.

**Blocked by:** 08 Undo, 09 Run safety edges

**Status:** ready-for-agent

- [ ] A test-build-only fault-injecting file system stops the program after the Nth change or alters a file at a chosen moment; it is chosen at compile time, never by an environment variable in the shipped program.
- [ ] Recovery runs first in every command that changes files. A planned Move with the file at its original path and matching identity becomes failed (interrupted) and is planned again by the next scan; at the destination with matching identity it becomes done; anything else becomes needs-review and nothing is touched.
- [ ] Crash-point tests: after the intent is saved, after the rename, after done, and between planning and moving; each restarts and checks the result.
- [ ] The re-estimate of the remaining work is written into this ticket when it is done.
