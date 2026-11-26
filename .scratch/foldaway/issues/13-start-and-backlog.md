# 13: `start` and Backlog

**What to build:** `foldaway start` is first-time setup: it creates the default rules file, shows a dry-run summary and asks one question about the Backlog.

**Blocked by:** 07 Receipt and `log`, 12 `status`

**Status:** ready-for-agent

- [ ] Creates the default rules file if none exists and never replaces an existing one.
- [ ] Prints a dry-run summary, then asks one y/N: tidy the Backlog (idle files already there) or leave them alone for good.
- [ ] No saves a cutoff time in the database; files added before the cutoff are never moved and new arrivals are unaffected. `run --backlog` asks again; Yes clears the cutoff.
- [ ] Ends by printing `brew services start foldaway` (foldaway never edits launchd) and says a Downloads permission prompt will appear once.
- [ ] Without a terminal it prints a clean error; `run` itself never prompts.
- [ ] Tests cover Yes, No, a later `run --backlog`, and the no-terminal error.
