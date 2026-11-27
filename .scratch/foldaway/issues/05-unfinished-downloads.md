# 05: Unfinished downloads

**What to build:** A file that is still downloading is left alone, with the Skip reason "still downloading", even when its idle time is 0.

**Blocked by:** 03 Dry run prediction

**Status:** done

- [x] A file is unfinished if its name ends in `.crdownload`, `.download`, `.part`, `.partial` or `.tmp`, or is a hidden `.com.<vendor>.<Browser>.*` file (as Brave writes); the list lives in one place so adding a browser is a one-line change.
- [x] A file under any other name must show equal size and modified time on two checks a few seconds apart, and again just before the move, even at `idle_hours = 0`. Documented as a heuristic.
- [x] The quarantine-attribute change is not used as a finished signal.
- [x] Tests cover each name above, a hidden temp file that becomes the final name and is then planned, and a file that changes between planning and the move check (using a test hook, not real timing where possible).
- [x] The temp-file name findings from `docs/research/09-prototype-verdict.md` are the test cases.

## Decisions made with the user (2026-11-26), to apply before merging

- The test override of the settle wait (`FOLDAWAY_TEST_SETTLE_SECONDS`) must exist only in builds with a CMake test-hooks define; the Homebrew build (ticket 16) leaves it off. Tests build with it on.
- `unsorted` keeps hiding files with temp names (they show as "still downloading" in the dry run).
- The hidden `.com.<vendor>.<Browser>.*` pattern stays general, as in ADR 0006.
- A growing file's reason depending on the size seen at listing time is accepted (noted in ticket 09).
- Also fix: CLAUDE.md still says "see ticket 05" for the database path, and its Status section lists only tickets 01-02 (the orchestrator updates CLAUDE.md after the wave).

## Outcome (2026-11-27)

Merged into local main with ticket 04's changes, 123/123 tests pass with sanitizers on a clean build. Codex and /code-review medium were run on every round. The check "again just before the move" exists as `Planner::still_settled` but nothing calls it until ticket 06's Mover does. The user decided the Planner does not re-check idle time after the wait: the Mover re-checks idle time, settled state, the Source folder and the destination just before each move. Xcode-style multi-config builds would make dry runs wait 3 seconds in Release; not handled (the project uses Makefiles).
