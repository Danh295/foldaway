# 05: Unfinished downloads

**What to build:** A file that is still downloading is left alone, with the Skip reason "still downloading", even when its idle time is 0.

**Blocked by:** 03 Dry run prediction

**Status:** ready-for-agent

- [ ] A file is unfinished if its name ends in `.crdownload`, `.download`, `.part`, `.partial` or `.tmp`, or is a hidden `.com.<vendor>.<Browser>.*` file (as Brave writes); the list lives in one place so adding a browser is a one-line change.
- [ ] A file under any other name must show equal size and modified time on two checks a few seconds apart, and again just before the move, even at `idle_hours = 0`. Documented as a heuristic.
- [ ] The quarantine-attribute change is not used as a finished signal.
- [ ] Tests cover each name above, a hidden temp file that becomes the final name and is then planned, and a file that changes between planning and the move check (using a test hook, not real timing where possible).
- [ ] The temp-file name findings from `docs/research/09-prototype-verdict.md` are the test cases.
