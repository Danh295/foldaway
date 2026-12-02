# 13: `start` and Backlog

**What to build:** `foldaway start` is first-time setup: it creates the default rules file, shows a dry-run summary and asks one question about the Backlog.

**Blocked by:** 07 Receipt and `log`, 12 `status`

**Status:** ready-for-agent

- [x] Creates the default rules file if none exists and never replaces an existing one.
- [x] Prints a dry-run summary, then asks one y/N: tidy the Backlog (idle files already there) or leave them alone for good.
- [x] No saves a cutoff time in the database; files already idle at the cutoff are never moved; files not yet idle then are tidied once idle, and new arrivals are unaffected (user decision, 2026-12-02). `run --backlog` asks again; Yes clears the cutoff.
- [x] Ends by printing `brew services start foldaway` (foldaway never edits launchd) and says a Downloads permission prompt will appear once.
- [x] Without a terminal it prints a clean error; `run` itself never prompts.
- [x] Tests cover Yes, No, a later `run --backlog`, and the no-terminal error.
