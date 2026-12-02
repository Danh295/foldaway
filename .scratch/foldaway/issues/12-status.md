# 12: `status`

**What to build:** `foldaway status` tells a user whether foldaway is working: the timer, the last Run, the last error and anything that needs review.

**Blocked by:** 09 Run safety edges, 11 Recovery for undo and review

**Status:** ready-for-agent

- [ ] Shows whether the background service is loaded (best effort), the last Run and when, and the number of Moves that need review.
- [ ] Shows the last error with its time; for a denied permission the message says: try running `foldaway run` once in a terminal, or grant access in System Settings (worded as a try, since restoring the grant is unverified).
- [ ] Read-only commands (`log`, `status`, `unsorted`) work while a Run is going.
- [ ] Tests cover a fresh install, after a good Run, after a denied permission and with a needs-review Move.
- [ ] From the ticket 09 review (user decided): scheduled-run failures that save no last error today (an unreadable rules file, a database error mid-run) are saved as the last error, by opening the database before reading the rules file, so `status` can say why the timer did nothing.
