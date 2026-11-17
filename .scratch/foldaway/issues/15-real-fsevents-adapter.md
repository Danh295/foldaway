# 15: Real FSEvents adapter

**What to build:** `watch` works against the real macOS file-change notifications. The adapter hands only paths to the existing loop and never decides anything itself.

**Blocked by:** 14 `watch` loop with a fake Watcher

**Status:** stretch (ADR 0005: the first release uses the 30-minute timer; build only if users ask for faster moves)

- [ ] File-level events are coalesced; the callback only enqueues paths; the stream is stopped and released cleanly on exit (verified by the sanitizer run).
- [ ] A smoke test creates real files in a temp folder and sees them sorted; it tolerates event delay.
- [ ] Root-changed, dropped-events, and event-ID-wrapped conditions trigger a full scan.
- [ ] Access-denied on the source folder is reported with where to fix it in System Settings; checked by hand once and the result recorded in the ticket.
