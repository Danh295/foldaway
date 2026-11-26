# 21: Real FSEvents adapter (stretch)

**What to build:** `watch` works against the real system folder events. Stretch.

**Blocked by:** 20 `watch` with a fake watcher

**Status:** needs-triage

- [ ] FSEventsWatcher on a dispatch queue with file-level, coalesced events; destination folders excluded.
- [ ] Real-event tests on a temporary folder; a periodic full scan stays as the backstop.
