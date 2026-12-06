# 29: Mover keeps its own preconditions

**What to build:** The Mover can only be made from a locked Session, undo chooses its own Run, and every Mover verb reports failure one way.

**Blocked by:** 24, 28

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Mover. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [ ] The Mover is built from a locked Session; `recover` and `undo` need no Planner
- [ ] Undo takes the latest undoable Run or Run N and reports "no such Run", "is an undo" and "nothing left to put back" as outcomes; the undo command loses its own choosing
- [ ] `fix`'s put-back and the Move it fixes are worked out by the Mover from the Record
- [ ] One failure channel: an error before any file is touched, a report field after; `carry_out` needs no second copy of the Rules
- [ ] The intent-record protocol is unchanged; the existing Mover and crash-point tests pass unchanged
- [ ] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [ ] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)
