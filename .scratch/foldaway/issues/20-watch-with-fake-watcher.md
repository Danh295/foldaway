# 20: `watch` with a fake watcher (stretch)

**What to build:** `foldaway watch` sorts files as they arrive, driven by a FakeWatcher in tests. Stretch: only if users ask for faster moves (ADR 0005).

**Blocked by:** 08 Undo

**Status:** needs-triage

- [ ] A Watcher interface with FakeWatcher; callbacks only enqueue paths and a single worker hands them to the Planner.
- [ ] Starts the watcher, then does a full scan, queues changes during the scan and serializes work; unsettled files are re-checked on a timer.
- [ ] Dropped or invalid history forces a full scan; while it runs the lock refuses other file-changing commands.
