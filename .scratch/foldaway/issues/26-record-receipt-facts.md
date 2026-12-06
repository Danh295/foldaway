# 26: Record: Receipt facts

**What to build:** Each Receipt's facts (moved, put back, left alone by Skip reason with examples, needing review, resolved, unfinished, whether undoable) come from the Record, and the Receipt printer only renders them.

**Blocked by:** 25

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Record. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [ ] `log` and `log --full` print exactly as today from the Record's Receipt facts
- [ ] The "words (detail)" split of stored reason text happens only inside the Record
- [ ] Whether a Run is undoable is decided in the Record
- [ ] Record tests cover a finished, an interrupted, an undone and an undo Run's facts
- [ ] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [ ] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)
