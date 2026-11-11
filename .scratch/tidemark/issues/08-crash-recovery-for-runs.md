# 08: Recovery after a crashed `run`

**What to build:** If the program stops in the middle of a run, the next file-changing command starts by working out what happened. This ticket adds the test build's fault-injecting Filesystem adapter, recovery that runs first in every command that changes files, and a crash test at every step of the move protocol.

**Blocked by:** 05 `run` moves files and records every move; 06 `run` handles the unhappy paths

**Status:** ready-for-agent

- [ ] The fault-injecting adapter wraps the real one, exists only in test builds chosen at compile time, and can stop the process after the Nth change or alter a file at a chosen moment.
- [ ] Crash after the planned records are saved: file untouched at the original path with matching identity, so the Move becomes failed (interrupted before move) and the next scan plans it again; it is never retried blindly.
- [ ] Crash after the rename but before done: file at the destination with matching identity, so the Move becomes done and nothing is moved twice.
- [ ] Anything else (file at neither path, a different file at either path, identity mismatch) becomes needs-review with no file touched.
- [ ] An interrupted Run ends in the interrupted state and is eligible for undo.
- [ ] Recovery runs first in `run` and `undo` before any new work, while the lock is held.
- [ ] Tests state clearly that they simulate the program stopping, not power loss.
