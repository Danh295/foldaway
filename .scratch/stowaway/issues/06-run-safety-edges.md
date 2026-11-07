# 06: `run` handles the unhappy paths

**What to build:** Real use hits problems. This ticket makes `run` safe around them without changing its happy path: only one file-changing command may run at a time, a move that would cross disks is skipped, one failing file never stops the run, and a file that changed after planning is skipped. It also reports differences from an earlier dry run.

**Blocked by:** 05 `run` moves files and records every move

**Status:** ready-for-agent

- [ ] A lock lets one file-changing command run at a time; a second one refuses to start with a message that says what is running; read-only commands are unaffected.
- [ ] A move whose rename reports a different-disk error is skipped with that reason and the file stays put; a test uses a small disk image created with the system tool and is skipped with a visible notice if that is unavailable.
- [ ] An unreadable or corrupt file is reported and skipped; the rest of the run completes and the run state ends finished.
- [ ] A file edited between planning and moving is skipped with the reason changed since planning.
- [ ] A file edited between a dry run and the real run is reported as a difference from the earlier prediction with a reason.
- [ ] A source or destination removed mid-run is reported, not a crash.
