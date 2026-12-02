# 14b: `fix` follow-ups from the ticket 13 review

**What to build:** three small fixes to the already-merged `fix` and Learned rule code, found while reviewing ticket 13.

**Blocked by:** 14 `fix` and Learned rules (done)

**Status:** ready-for-agent

- [ ] `fix` names the moved file with its name as it is on disk, not the letter case the user typed.
- [ ] Two `fix` runs at the same time cannot add duplicate enabled Learned rules for the same extension and folder (check again under the Lock before adding).
- [ ] A Learned rule's name (which includes the extension) is printed through the shared escaping helper everywhere it appears.
