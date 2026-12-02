# 09: Run safety edges

**What to build:** A run copes with a denied permission, a bad file, a vanished folder and a held lock without losing files or going silent.

**Blocked by:** 06 Journaled move

**Status:** ready-for-agent

- [x] A denied permission (EPERM) on a Source folder is recorded as the last error with its time, moves nothing, and is never reported as an empty folder.
  - Note: the record is a new `last_error` table (migration 2, one row, a later error replaces it), written only by a real `run`, never by a dry run. EACCES (Unix permissions) and EPERM (a reset or denied macOS grant) are both recorded; EPERM's message adds the try-this text from ADR 0006. A denied folder gets no "Source folder" heading, while an empty one is shown as "(empty)". Other readable Source folders are still tidied (per folder, not global). Clearing the last error after a good run is left to ticket 12 (`status`).
  - Note: the last error is saved after the Moves, so failing to save it never stops readable Source folders being tidied; that failure is printed and the run exits 1 (scheduled too, as the record could not be written). A folder that can be listed but not searched (read without execute) is also reported as unreadable, not as a list of broken files.
- [x] One unreadable or failing file is reported and skipped; the rest of the run carries on.
  - Note: tested with an immutable file (the rename fails with EPERM) among three: the other two move and the run exits non-zero.
- [x] A Source or destination folder removed mid-run is handled and reported.
  - Note: the Mover's checks from ticket 06 already refuse the rest with "folder changed since planning"; tests now cover removal (not only replacement), and a gone Source folder says "the Source folder is gone". A destination folder that existed when planned and is removed mid-run is not made again.
- [x] `run --scheduled` (hidden from help) exits 0 silently when the lock is held; a manual `run` prints a message and exits non-zero.
  - Note: a scheduled run takes the lock before reading the rules file, so it stays silent even while another command (such as `start`) has the rules file half-written. A manual run still reads the rules first, so a missing rules file makes nothing on disk.
- [ ] Tests cover each case; permission denial is also checked by hand once with a reset grant and recorded.
  - Note: the automated tests use `chmod` (EACCES); the EPERM message is unit-tested. The manual check with a reset grant (`tccutil reset`) changes the real system's permissions, so it is left for the user, together with the timer ticket's manual check (ticket 16).
- [x] From the ticket 03 review: one file that cannot be inspected (anything other than "it vanished", for example a disk error) is reported and skipped, not a reason to report the whole Source folder unreadable (spec: "one unreadable file among many").
  - Note: a listing error is kept with that one entry, which gets "file cannot be read" with the system's words, unless the folder itself cannot be searched (EACCES or EPERM, confirmed by looking at "." inside it), which makes the whole folder unreadable. An excluded name (`.DS_Store`) stays "excluded" even when it cannot be looked at. A name in a destination folder that cannot be looked at (EACCES or EPERM on that one entry) counts as taken, never free; this per-entry case needs a macOS access rule and cannot be made with `chmod`, so it has no automated test.
- [x] From the ticket 03 review, edge cases to settle here or drop with a note: a file name another planned move needs as a folder (a file `Archive` and a destination `~/Sorted/Archive`); a ` (2)` counter pushing a name past the length limit; a symlink to `/Volumes` hiding an unplugged drive; case-insensitive name comparison on a case-sensitive disk adding an unneeded counter; control characters in file names printed as they are; an empty Source folder getting no heading in the dry run.
  - Note, file `Archive` versus folder `~/Sorted/Archive`: dropped. Whichever goes first wins; the other gets "destination is not a folder", a "move failed" for the folder it cannot make, or a ` (2)` name. Never a lost file; only the dry run's prediction can differ.
  - Note, name past the length limit: dropped. The rename fails with "File name too long" and the Move ends in "move failed"; nothing is lost.
  - Note, link to `/Volumes`: settled. A destination reached through a link to `/Volumes` (such as `~/Drives/Backup/Sorted`) whose drive is not plugged in is now "different disk"; before, it was taken for the boot disk.
  - Note, case folding on a case-sensitive disk: dropped. At worst a ` (2)` name that was not needed; never an overwrite.
  - Note, control characters: settled (next criteria).
  - Note, empty Source folder: settled. The dry run prints its heading with "(empty)"; a folder that cannot be read has no heading. The real run's output is left to ticket 07's Receipt.
- [x] From the ticket 03 review: a rule destination that is a link to, or otherwise the same folder (by identity) as, a Source folder other than the file's own is detected, so files cannot bounce between Source folders. Decide which Skip reason to use. (`rules check` already rejects the same-spelling and different-letter-case cases.)
  - Note: a new Skip reason, "destination is a Source folder", checked by the Planner and again by the Mover just before each move. A Source folder that does not exist yet is compared by path (links followed, letter case ignored), so a move cannot make it by another spelling. Messages from `rules check` (rule names, problems) and skip details are printed through `printable` too.
- [x] From the ticket 03 review: control characters in file names (for example `Icon\r`) are escaped in printed output; a destination foldaway cannot check (for example a permission error) gets its own reason instead of "different disk"; the destination's disk and identity are looked up once per Plan, not once per file.
  - Note: names, rule names and paths are printed through `printable` (`\n`, `\r`, `\t`, `\xNN`); the record keeps the real names. The new Skip reason is "destination cannot be checked" with the system's words. The destination checks are made once per destination on each of the Plan's two looks (before and after the readiness wait, because the folder may change during the wait).
- [x] From the ticket 03 review: if foldaway cannot look inside an existing destination folder (no permission), every name looks free and the dry run may predict a plain name that is already taken. Needs a Skip reason (do not treat "cannot look" as "taken", which would make the counter search loop forever).
  - Note: "destination cannot be checked", the same reason as above.
- [x] From the ticket 05 review (accepted by the user): a file growing under its final name with a minimum-size rule can show "no matching rule" instead of "still downloading", because rules see the size at listing time. Only the reason shown can be off; the file is not moved either way.
  - Note: accepted; no change.
- [x] From the ticket 05 review: the Mover (ticket 06) must call `Planner::still_settled` just before each move and re-check the Source folder and the destination, because the Plan is a prediction made up to 3 seconds earlier.
  - Note: done in ticket 06 (`Mover::changed_since_plan`), covered by the Mover tests.
- [x] From the ticket 06 review (race gaps accepted by the user for now): a parent folder of a missing destination (such as `~/Sorted` for `~/Sorted/PDFs`) replaced between the Mover's last check and its `mkdir` is not noticed, because the check then accepts the folder the Run just made; and idle dates are not read again before each `name (N)` retry (only size, modified time, identity and the folders are), so a file opened during the retries can still move. Settle each or drop it with a note.
  - Note: both dropped. They need another program to act within milliseconds, and the spec puts protection against another program racing the same file out of scope. Neither can overwrite or delete a file.
- [x] From the ticket 06 review (accepted by the user): folders the Mover makes for a Move that is then refused stay on disk (never a deletion), and if the whole Run moved nothing, no record says who made them. Decide whether to record them.
  - Note: not recorded. Folders are never deleted and the spec already says created folders stay; recording them would only matter if foldaway ever removed folders.
- [x] From the ticket 06 review (decided by the user): a manual `run` exits non-zero when any Move ended in "move failed"; scheduled runs follow `--scheduled`. Today it exits 0.
  - Note: a scheduled run exits 0 for what is already in the record (failed Moves, the last error) and 1 only when the record itself could not be written.
- [x] From the ticket 06 review: a destination link repointed after planning to a folder an earlier Move of the same Run made is accepted by the Mover (part of the accepted race gaps above).
  - Note: dropped with the race gaps above.
