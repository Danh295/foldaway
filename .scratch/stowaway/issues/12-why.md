# 12: `why` explains a file

**What to build:** The user runs `why report.pdf` and learns either which rule moved it (with the run and time) or why it is currently left alone, using the same reason vocabulary as the dry run.

**Blocked by:** 03 `run --dry-run` prints the prediction; 05 `run` moves files and records every move

**Status:** ready-for-agent

- [ ] For a moved file: rule name, the frozen copy of the rule as it was, run, original and destination paths.
- [ ] For a file not moved: the current skip reason from the Planner (no matching rule, still downloading, wrong kind of item, different disk).
- [ ] For an unknown path or name: a clear message, never a crash.
- [ ] Works while `watch` is running; changes nothing.
