# 22: Rules module: the Rules for each purpose

**What to build:** Every command gets its Rules from one call per purpose (Run / fix, preview, check / setup) that applies the missing-file policy, leaves out foldaway's own data folder, adds enabled Learned rules last where today's commands do, and returns problems and notices as values the CLI formats as today.

**Blocked by:** 21

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Rules. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [ ] Run / fix: no rules file means refuse; preview: default Rules in memory with today's notice; check / setup: create the default file, and check also reports a destination inside foldaway's data folder
- [ ] Every purpose leaves out a Source folder that is foldaway's own data folder, with today's warning
- [ ] Learned rules are added after the user's Rules for Run, preview and setup only; `rules check` and `fix` stay as today
- [ ] Problems come back in file order; a timer Run also gets them as plain lines to save as the last error
- [ ] A Rule carries a tag saying whether it came from the rules file or is a Learned rule (and which)
- [ ] In-process Rules tests cover each purpose, problem order and the data-folder rules; the CLI's rule loading and leave-out helpers are deleted
- [ ] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [ ] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

Note: Learned rules are read through the Session's temporary raw database until ticket 25.
