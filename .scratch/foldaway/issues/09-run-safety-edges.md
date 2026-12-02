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
- [ ] From the ticket 03 review: a rule destination that is a link to, or otherwise the same folder (by identity) as, a Source folder other than the file's own is detected, so files cannot bounce between Source folders. Decide which Skip reason to use. (`rules check` already rejects the same-spelling and different-letter-case cases.)
- [ ] From the ticket 03 review: control characters in file names (for example `Icon\r`) are escaped in printed output; a destination foldaway cannot check (for example a permission error) gets its own reason instead of "different disk"; the destination's disk and identity are looked up once per Plan, not once per file.
- [ ] From the ticket 03 review: if foldaway cannot look inside an existing destination folder (no permission), every name looks free and the dry run may predict a plain name that is already taken. Needs a Skip reason (do not treat "cannot look" as "taken", which would make the counter search loop forever).
- [ ] From the ticket 05 review (accepted by the user): a file growing under its final name with a minimum-size rule can show "no matching rule" instead of "still downloading", because rules see the size at listing time. Only the reason shown can be off; the file is not moved either way.
- [ ] From the ticket 05 review: the Mover (ticket 06) must call `Planner::still_settled` just before each move and re-check the Source folder and the destination, because the Plan is a prediction made up to 3 seconds earlier.
- [ ] From the ticket 06 review (race gaps accepted by the user for now): a parent folder of a missing destination (such as `~/Sorted` for `~/Sorted/PDFs`) replaced between the Mover's last check and its `mkdir` is not noticed, because the check then accepts the folder the Run just made; and idle dates are not read again before each `name (N)` retry (only size, modified time, identity and the folders are), so a file opened during the retries can still move. Settle each or drop it with a note.
- [ ] From the ticket 06 review (accepted by the user): folders the Mover makes for a Move that is then refused stay on disk (never a deletion), and if the whole Run moved nothing, no record says who made them. Decide whether to record them.
- [ ] From the ticket 06 review (decided by the user): a manual `run` exits non-zero when any Move ended in "move failed"; scheduled runs follow `--scheduled`. Today it exits 0.
- [ ] From the ticket 06 review: a destination link repointed after planning to a folder an earlier Move of the same Run made is accepted by the Mover (part of the accepted race gaps above).
- [ ] From the ticket 07 review (user decided): move `printable()` out of the receipt code into one shared header used by `run`, the dry run, `unsorted`, `log` and the other printed paths; it escapes ASCII controls, C1 codes (U+0080-U+009F) and bidi characters.
- [ ] From the ticket 06 review (user decided): a destination spelled through the `/System/Volumes/Data/...` firmlink is caught by the "not into foldaway's data folder" check by comparing folder identity (disk and inode), in the Mover and in `rules check`.
