# 37: Contract: remove what the reshape left behind

**What to build:** Nothing from the old shape remains: no command reaches the database, no leftover helper module exists only to group code used near the start of a command, and a boundary test keeps it that way.

**Blocked by:** 31, 32, 34, 35, 36

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Absorbed cleanups; Further Notes. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [ ] The existing source-text boundary test also checks that only the Session, the Record and the Mover reach the database, and that no command module reads standard input or writes to an output stream
- [ ] Any helper module left empty or grab-bag by tickets 19-36 is folded or deleted; small header grab-bags are split by concept
- [ ] CLAUDE.md's module list matches the new modules
- [ ] Every existing test passes, with sanitizers, and no existing assertion is weakened (this ticket extends the boundary test); command text, order within stdout and within stderr, and exit statuses are unchanged
- [ ] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)
