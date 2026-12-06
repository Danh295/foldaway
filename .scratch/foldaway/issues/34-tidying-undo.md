# 34: Tidying: undo as a report

**What to build:** `undo` is a Tidying command that returns an Undo report (Recovery's outcome, what was put back, what was left and why, the Learned rules kept), rendered by the CLI as today.

**Blocked by:** 33

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Command groups. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [ ] No database still means "Nothing to undo" with nothing made
- [ ] Undo's outcomes from the Mover map to today's messages and exit statuses in the CLI adapter
- [ ] Seam tests for undo of the latest Run, of Run N, of an undo Run, and of a Run with nothing left
- [ ] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [ ] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)
