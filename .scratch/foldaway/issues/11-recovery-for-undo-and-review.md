# 11: Recovery for undo and review

**What to build:** An interrupted undo is recovered the same way, and a person can close a needs-review Move.

**Blocked by:** 10 Crash recovery for runs

**Status:** ready-for-agent

- [ ] Crash-point tests for undo: after its intent is saved, after the reverse rename, after done.
- [ ] `undo` of an interrupted Run works.
- [ ] `review resolve <id>` marks a needs-review Move resolved and never touches a file.
- [ ] A Move whose outcome cannot be determined is marked needs-review and nothing is changed.
- [ ] From ticket 08: a reverse Move that is still planned (an undo that stopped) or needs review keeps its file out of every later undo (bare `undo` passes over it; `undo --run N` reports it as unsettled). Recovery must settle a stopped reverse Move by comparing file identity at both paths.
- [ ] From ticket 08: `review resolve` must say whether resolving a needs-review reverse Move (or original Move) makes the original Move undoable again, and the tests must show it.
- [ ] From ticket 08: `undo` runs recovery first, like every command that changes files, once ticket 10 lands.
