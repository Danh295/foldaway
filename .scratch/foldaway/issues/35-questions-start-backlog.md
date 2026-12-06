# 35: Questions: start and run --backlog as look and answer

**What to build:** `start` and `run --backlog` are split into a look call that returns what the Backlog question needs and an answer call on the same open locked Session; the CLI asks with today's prompt.

**Blocked by:** 33

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Questions. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [ ] The Lock is held from before the question until the answer is saved (and for `run --backlog`, through the Run)
- [ ] `start`'s look returns the setup-summary Plan (and creates the default rules file as today); the timer advice is rendered by the CLI
- [ ] The terminal check and reading answers happen only in the CLI adapter
- [ ] Seam tests answer Yes and No without a terminal
- [ ] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [ ] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)
