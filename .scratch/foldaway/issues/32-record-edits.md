# 32: Record edits: review resolve and rules learned on/off as reports

**What to build:** `review resolve` and `rules learned on/off` are Record-edit commands that return reports through an unlocked Session, rendered by the CLI as today.

**Blocked by:** 30

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Command groups. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [ ] "No such Move", "does not need review", "already resolved" and the undo-again advice are report facts
- [ ] Neither command takes the Lock or runs Recovery, as today
- [ ] Seam tests for both, following ticket 30's pattern
- [ ] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [ ] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)
