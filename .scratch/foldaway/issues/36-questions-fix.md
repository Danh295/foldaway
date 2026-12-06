# 36: Questions: fix as look and do

**What to build:** `fix` is split into a look call (its own locked Session: Recovery, refuse if held for review, where the file is, whether "from now on" may be offered) and a do call (a second locked Session that re-checks nothing changed, moves the file and adds the Learned rule); the CLI asks with today's prompts.

**Blocked by:** 33

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Questions. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [ ] The Lock is let go between look and do, as today
- [ ] "Changed while you answered", "held for review", "not moved by foldaway and not in a Source folder" and folder problems are outcomes the CLI words as today
- [ ] The Learned rule is checked again inside the second Session before it is added, as today
- [ ] Seam tests cover a file foldaway moved, a file in a Source folder, a change between look and do, and learning a rule
- [ ] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [ ] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)
