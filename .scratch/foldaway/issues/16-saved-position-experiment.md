# 16: Saved-position experiment

**What to build:** Find out, with numbers, whether resuming from a saved event position beats a full scan after downtime. The decision rule is fixed in advance: replay ships only if it is at least five times faster than a full scan at 100,000 files. Either result is a valid outcome and goes in the README.

**Blocked by:** 15 Real FSEvents adapter

**Status:** stretch (ADR 0005: the first release uses the 30-minute timer; build only if users ask for faster moves)

_Stretch since ADR 0004: do it only if time remains after the core (tickets 13, 17 and 18)._

- [ ] A repeatable benchmark creates a folder of 100,000 small files and measures a full scan and a catch-up from a saved position, with machine, disk, build type, and cache state recorded.
- [ ] The saved position is stored per disk, written only after the matching state is committed and only past files that are settled and handled; unsettled files are never skipped past (a test covers this).
- [ ] If the rule is met, replay is enabled by default with the full scan as the fallback for any untrustworthy history; if not, replay is removed or left disabled.
- [ ] The README states the measured numbers and the decision, including if the result was negative.
- [ ] No claim of a speedup appears anywhere that this benchmark does not support.
