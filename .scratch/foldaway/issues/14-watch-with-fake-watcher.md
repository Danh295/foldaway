# 14: `watch` loop with a fake Watcher

**What to build:** The user runs `watch` and new files are sorted as they arrive. The Watcher is a real seam with a fake for tests, so this ticket delivers the whole watching behaviour against scripted events, before any real system events.

**Blocked by:** 04 Leave unfinished downloads alone; 08 Recovery after a crashed `run`

**Status:** stretch (ADR 0005: the first release uses the 30-minute timer; build only if users ask for faster moves)

_Core since ADR 0004 (the headline is "leave it running"). Plan this after the user session in ticket 18._

- [ ] Starts the watcher, then does a full scan, queues changes that arrive during the scan, and works through them one at a time under the lock.
- [ ] Recovery runs first, as in every file-changing command.
- [ ] An unsettled file is re-checked on a timer; a test shows a file that finishes growing with no further event is still sorted.
- [ ] A dropped-events or history-invalid event from the fake forces a full scan; a test covers it.
- [ ] Destination folders produce no work; a sorted file does not trigger itself again.
- [ ] A second file-changing command while `watch` runs refuses to start with a message that says to stop `watch` first.
- [ ] Read-only commands work while `watch` is running.
