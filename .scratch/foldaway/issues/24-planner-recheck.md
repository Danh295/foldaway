# 24: Planner owns the re-check before each rename

**What to build:** The Mover asks the Planner whether a Move is still valid just before its rename (still settled, still idle at the time of the check, folders unchanged, destination still usable), and `fix` checks its chosen folder through a Planner verb.

**Blocked by:** 23

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Planner. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [ ] The Planner offers a re-check of one Decision; the Mover no longer reads the Decision fields only it read before, and those fields become private to the Planner
- [ ] The idle check is called only from the Planner; the re-check keeps using the time at the check
- [ ] `fix` checks a chosen folder through the Planner without rebuilding the Source folders itself
- [ ] The re-check and the folder check get direct Planner tests (today they are covered only through the Mover and `fix`)
- [ ] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [ ] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)
