# 30: Looking I: status, log and rules learned as reports

**What to build:** `status`, `log` and `rules learned` are Looking commands that return reports through an unlocked Session; the CLI renders them as today. This ticket sets the pattern (report, CLI rendering, exit status in the CLI adapter, in-process seam tests) the later command tickets follow.

**Blocked by:** 28

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Command groups; CLI adapter; Testing Decisions. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [ ] The three commands take no output streams; the CLI adapter renders their reports and decides their exit status
- [ ] `status`'s timer and rules-file facts are gathered by the command, not by its printer
- [ ] In-process seam tests call Looking with the test fixture and check report values
- [ ] The pattern is written down briefly in the module's interface comment for later tickets
- [ ] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [ ] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)
