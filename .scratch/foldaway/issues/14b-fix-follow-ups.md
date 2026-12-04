# 14b: `fix` follow-ups from the ticket 13 review

**What to build:** three small fixes to the already-merged `fix` and Learned rule code, found while reviewing ticket 13.

**Blocked by:** 14 `fix` and Learned rules (done)

**Status:** done

- [x] `fix` names the moved file with its name as it is on disk, not the letter case the user typed.
- [x] Two `fix` runs at the same time cannot add duplicate enabled Learned rules for the same extension and folder (check again under the Lock before adding).
- [x] A Learned rule's name (which includes the extension) is printed through the shared escaping helper everywhere it appears.

## Outcome (2026-12-03)

Built by a worker on branch `ticket-14b` (4 commits), merged into local main; 408/408 tests pass with sanitizers on a clean build. `/code-review` medium against main: four nits; two fixed in the harness (pipes closed if writing answers fails; a pipe poll error no longer spins), two accepted (below).

- Name on disk: `fix` lists the file's folder and takes the entry that matches by folded name and the same disk and inode, so the intent record, messages and database use the disk's spelling. If the folder cannot be listed it falls back to the typed name (the old behaviour). Tests skip on a case-sensitive disk.
- Two fixes at once: two *enabled* duplicates were already impossible (adding a rule turns the others off); the real bug was a second identical rule with the first turned off. Now `fix` checks again under the Lock and prints "Learned rule N (...) already sends .ext files there." instead of adding one. Tested with two real processes through a new harness helper, `Sandbox::start_answering`.
- Escaping: already true on main everywhere a Learned rule's name is printed; a regression test (a tab in the extension, checked in every output) now keeps it true.

User decisions: criterion 3 counts as done with the regression test; the rare reverse race (fix A skips the "from now on" question because a rule exists, fix B turns that rule off meanwhile, A adds nothing) is accepted, with a comment in the code; letter case typed in a *parent folder* (`~/downloads/x.pdf`) stays as typed unless a real user hits it.
