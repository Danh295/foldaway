# 38: `run` says it is waiting while it checks files are finished

**What to build:** `foldaway run` (and the dry run) show nothing for about 3 seconds while the settle check waits to see that files are no longer changing. In the ticket 18 demo, and for a new user, it looks as if the command has hung. Print one short line first, for example "Checking that files have finished downloading...", only in a terminal and only when the wait actually happens.

**Blocked by:** none

**Status:** ready-for-agent

- [ ] A Run or dry run that waits on the settle check says so before waiting, in plain words from `GLOSSARY.md`.
- [ ] The timer's Run (`run --scheduled`) stays silent unless it moves files or fails (its output goes to the service log).
- [ ] Exact-text tests that cover this output are updated on purpose, and a test proves the line appears only when the wait happens.

Found by the ticket 18 demo worker (2026-12-06).
