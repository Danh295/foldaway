# 11: Recovery for undo and review

**What to build:** An interrupted undo is recovered the same way, and a person can close a needs-review Move.

**Blocked by:** 10 Crash recovery for runs

**Status:** ready-for-agent

- [ ] Crash-point tests for undo: after its intent is saved, after the reverse rename, after done.
- [ ] `undo` of an interrupted Run works.
- [ ] `review resolve <id>` marks a needs-review Move resolved and never touches a file.
- [ ] A Move whose outcome cannot be determined is marked needs-review and nothing is changed.
