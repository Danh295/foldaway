# 09: Run safety edges

**What to build:** A run copes with a denied permission, a bad file, a vanished folder and a held lock without losing files or going silent.

**Blocked by:** 06 Journaled move

**Status:** ready-for-agent

- [ ] A denied permission (EPERM) on a Source folder is recorded as the last error with its time, moves nothing, and is never reported as an empty folder.
- [ ] One unreadable or failing file is reported and skipped; the rest of the run carries on.
- [ ] A Source or destination folder removed mid-run is handled and reported.
- [ ] `run --scheduled` (hidden from help) exits 0 silently when the lock is held; a manual `run` prints a message and exits non-zero.
- [ ] Tests cover each case; permission denial is also checked by hand once with a reset grant and recorded.
