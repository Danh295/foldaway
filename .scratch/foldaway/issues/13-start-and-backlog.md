# 13: `start` and Backlog

**What to build:** `foldaway start` is first-time setup: it creates the default rules file, shows a dry-run summary and asks one question about the Backlog.

**Blocked by:** 07 Receipt and `log`, 12 `status`

**Status:** done

- [x] Creates the default rules file if none exists and never replaces an existing one.
- [x] Prints a dry-run summary, then asks one y/N: tidy the Backlog (idle files already there) or leave them alone for good.
- [x] No saves a cutoff time in the database; files already idle at the cutoff are never moved; files not yet idle then are tidied once idle, and new arrivals are unaffected (user decision, 2026-12-02). `run --backlog` asks again; Yes clears the cutoff.
- [x] Ends by printing `brew services start foldaway` (foldaway never edits launchd) and says a Downloads permission prompt will appear once.
- [x] Without a terminal it prints a clean error; `run` itself never prompts.
- [x] Tests cover Yes, No, a later `run --backlog`, and the no-terminal error.

## Outcome (2026-12-02)

Merged into local main with ticket 14, 386/386 tests pass with sanitizers on a clean build. /code-review medium ran (Codex retired). The Backlog cutoff is schema migration 7: any database left at version 6 by the pre-merge ticket 13 branch must be deleted. User decisions: answering No freezes only files already idle at the cutoff (added before it and idle by it under the matching Rule's idle time; dates after the cutoff are ignored, so opening an old file does not free it); editing `idle_hours` after setup moves the Backlog boundary (noted in GLOSSARY.md); `fix` still moves a Backlog file. One prompt module (`src/prompt.*`) serves `fix`, `start` and `run --backlog`.
