# 23: Planner: a Plan for a named purpose

**What to build:** Callers ask the Planner for a Plan for a Run, a preview, a setup summary or match only, with the needs-review holds, the Backlog cutoff and the reserved data folder taken from the Session, instead of configuring it step by step.

**Blocked by:** 22

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Planner. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [ ] The four purposes reproduce today's deliberate differences: a Run (readiness wait, everything), preview (dry run and `why`), setup summary (`start`: the Backlog shown, not held back), match only (`unsorted`)
- [ ] Preview with an unreadable Record makes the Plan without holds and Learned rules and returns today's warning, naming the command, as a value
- [ ] The readiness wait's length comes from the hooks module
- [ ] No caller calls the Planner's setters; the shared preview helper and the hand-configured copies in `run` and `start` are deleted
- [ ] Planner tests cover each purpose
- [ ] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [ ] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

Note: Holds and the Backlog cutoff come through the Session's temporary raw database until ticket 25.
