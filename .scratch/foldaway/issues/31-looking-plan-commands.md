# 31: Looking II: dry run, why and unsorted as reports

**What to build:** The dry run, `why` and `unsorted` are Looking commands that return reports (the Plan's Decisions, a file's stories plus its current Decision, the Unsorted files), rendered by the CLI as today.

**Blocked by:** 30

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Command groups. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [ ] `why` no longer filters while printing; its report holds the matches, and the CLI's "no record" / "cannot be read" messages and exit status come from report facts
- [ ] Source folders that could not be read are report facts, printed on stderr as today
- [ ] Seam tests for each command, following ticket 30's pattern
- [ ] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [ ] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)
