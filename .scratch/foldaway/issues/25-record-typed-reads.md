# 25: Record: typed reads for status, review, holds, Learned rules and the Backlog

**What to build:** A Record module answers `status`, `review resolve`'s lookup, the needs-review holds, the Learned rules and the Backlog cutoff in glossary words with typed Move states and Run kinds; Rules and the Planner read through it, and stored Skip-reason text is matched only inside it.

**Blocked by:** 23

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Record. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [ ] Move state, Run kind and Run state leave the Record as enumerations (the unused Move-state type is used); no caller compares state strings
- [ ] The "move failed" match on stored reason text happens only inside the Record; no schema change
- [ ] "What counts as moved" (done or undone) is defined once in the Record
- [ ] Rules and the Planner get Learned rules, holds and the Backlog cutoff from the Record
- [ ] Record tests cover the typed reads and the reason-text match, including a reason with a detail in brackets
- [ ] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [ ] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)
