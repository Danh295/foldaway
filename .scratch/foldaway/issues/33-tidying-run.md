# 33: Tidying: run as a report

**What to build:** `run` is a Tidying command that returns a Run report; the CLI adapter renders it, decides the exit status with today's rules in one place, and shows the banner after the Lock is let go.

**Blocked by:** 29, 30

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Command groups; CLI adapter. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [ ] The timer Run's order is kept inside the command: before-setup makes nothing and exits 0; the Lock is taken before reading the rules file; unusable rules are saved as the last error
- [ ] The report holds Recovery's outcome, each Decision's result (moved, needs review, left alone and why, not tried), Source folders not read, and a record that could not be finished
- [ ] Exit-status rules (timer vs manual, Recovery flagged needs review, last error not saved) live in the CLI adapter only
- [ ] The banner is shown by the CLI adapter after the locked Session ends
- [ ] Seam tests cover a Run that moves, one that moves nothing, a timer Run with the Lock held, and a record that stops part way
- [ ] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [ ] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)
