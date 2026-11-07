# 04: Leave unfinished downloads alone

**What to build:** Files that are still being downloaded are never predicted to move. Partial-download names are skipped outright, and other files must be unchanged across two checks a few seconds apart. The dry run says 'still downloading' for them.

**Blocked by:** 03 `run --dry-run` prints the prediction

**Status:** ready-for-agent

- [ ] Names ending `.crdownload`, `.part`, or `.download`, and anything inside a `.download` folder, are skipped with the reason still downloading; the suffix list is configurable.
- [ ] Any other file must show the same size and modified time on two checks about three seconds apart (configurable); a file that changes between checks is skipped with that reason.
- [ ] A time source is injected so tests do not sleep for real; a test covers a file that grows between checks and one that does not.
- [ ] The documentation states that this is a heuristic, not a guarantee.
