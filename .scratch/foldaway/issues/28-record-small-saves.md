# 28: Record: small saves; the database leaves the Session

**What to build:** The saves that never touch a file (resolve a review, keep or clear the Backlog cutoff, add or switch a Learned rule, save or clear the last error) are Record verbs next to the reads of the same facts, and no command reaches the database any more.

**Blocked by:** 26, 27

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Record. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [ ] Each save keeps today's Lock rules (resolve and Learned on/off without the Lock; Backlog, Learned-rule add and last error inside a locked Session)
- [ ] The Session no longer hands out the raw database; only the Session, the Record and the Mover reach it
- [ ] The run-safety and Learned-rule helpers emptied by this move are deleted
- [ ] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [ ] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)
