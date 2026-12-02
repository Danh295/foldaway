# 12: `status`

**What to build:** `foldaway status` tells a user whether foldaway is working: the timer, the last Run, the last error and anything that needs review.

**Blocked by:** 09 Run safety edges, 11 Recovery for undo and review

**Status:** done

- [x] Shows whether the background service is loaded (best effort), the last Run and when, and the number of Moves that need review.
- [x] Shows the last error with its time; for a denied permission the message says: try running `foldaway run` once in a terminal, or grant access in System Settings (worded as a try, since restoring the grant is unverified).
- [x] Read-only commands (`log`, `status`, `unsorted`) work while a Run is going.
- [x] Tests cover a fresh install, after a good Run, after a denied permission and with a needs-review Move.
- [x] From the ticket 09 review (user decided): scheduled-run failures that save no last error today (an unreadable rules file, a database error mid-run) are saved as the last error, by opening the database before reading the rules file, so `status` can say why the timer did nothing.
- [x] From the ticket 09 review (user decided): the last error is cleared after a run that reads every Source folder, so it does not go stale; it is stored already escaped, one line per Source folder, and printed as it is.
  - Note (user decision, ticket 12): "stored already escaped ... printed as it is" is replaced by the ticket 08 criterion below: the last error is stored as plain text, one line per problem, and escaped once where `status` prints it. It is cleared by a real `run` that reads every Source folder and records everything; a dry run never clears it.
- [x] From the ticket 09 review (user decided): `status` shows failed and needs-review Moves from the moves record (a scheduled run exits 0 on a failed move and saves no last error for it).
- [x] From the ticket 08 review (user decided): the last-error text is stored unescaped and escaped only where `status` prints it, so it is never escaped twice (change ticket 09's storing code).
- [x] From the ticket 08 review (user decided): the shared escaping helper also escapes invisible characters it misses today: U+200B-U+200D, U+2060, U+FEFF, U+206A-U+206F and the tag characters (U+E0000 up).

## Outcome (2026-12-02)

Merged into local main, 327/327 tests pass with sanitizers on a clean build. /code-review medium ran twice (Codex retired). User decisions: a sort Run where any Move failed is kept (hidden from `log` and `undo`; only the latest all-failed Run is kept) so `status` can show the failures; a timer run with a broken or missing rules file saves it as the last error and exits 0; the last error is stored unescaped and escaped once when printed (criterion 16 replaces 14's wording); U+200C and U+200D are escaped only where they could hide something (beside ASCII, at the ends, beside other escaped characters), so emoji and non-Latin names print unchanged. No schema migration was added.
