# 09: Run safety edges

**What to build:** A run copes with a denied permission, a bad file, a vanished folder and a held lock without losing files or going silent.

**Blocked by:** 06 Journaled move

**Status:** ready-for-agent

- [ ] A denied permission (EPERM) on a Source folder is recorded as the last error with its time, moves nothing, and is never reported as an empty folder.
- [ ] One unreadable or failing file is reported and skipped; the rest of the run carries on.
- [ ] A Source or destination folder removed mid-run is handled and reported.
- [ ] `run --scheduled` (hidden from help) exits 0 silently when the lock is held; a manual `run` prints a message and exits non-zero.
- [ ] Tests cover each case; permission denial is also checked by hand once with a reset grant and recorded.
- [ ] From the ticket 03 review: one file that cannot be inspected (anything other than "it vanished", for example a disk error) is reported and skipped, not a reason to report the whole Source folder unreadable (spec: "one unreadable file among many").
- [ ] From the ticket 03 review, edge cases to settle here or drop with a note: a file name another planned move needs as a folder (a file `Archive` and a destination `~/Sorted/Archive`); a ` (2)` counter pushing a name past the length limit; a symlink to `/Volumes` hiding an unplugged drive; case-insensitive name comparison on a case-sensitive disk adding an unneeded counter; control characters in file names printed as they are; an empty Source folder getting no heading in the dry run.
