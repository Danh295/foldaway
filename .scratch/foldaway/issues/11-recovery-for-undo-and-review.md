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
  - Note (ticket 10): done; `undo` calls `recover_first` (`src/command_setup.*`). The fault hooks (`Sandbox::stop_before_rename` and friends) count undo's renames too.
- [ ] From the ticket 10 review: until this ticket, a stopped undo's reverse Moves stay planned and its Run stays running, so recovery says nothing about it and `log` shows it "not finished: still going" indefinitely. `Database::unfinished_moves` leaves out reverse Moves and `interrupt_settled_runs` skips a Run with planned Moves; settle reverse Moves there (done through `mark_reversed`, failed, or needs-review) so the Run becomes interrupted.
- [ ] From the ticket 10 review (user decided): the Planner skips any file at the path of an unresolved needs-review Move, with a new Skip reason "needs review" (added to GLOSSARY.md), so "nothing is changed until a person looks" holds within the same `run`; `review resolve` lifts the skip.
