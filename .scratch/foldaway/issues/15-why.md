# 15: `why`

**What to build:** `foldaway why <path or name>` says which Rule (or Learned rule) moved a file, or why it was left alone.

**Blocked by:** 07 Receipt and `log`, 14 `fix` and Learned rules

**Status:** ready-for-agent

- [ ] For a moved file: the rule, the Run and when, using the current or the original name.
- [ ] For a file left alone: the Skip reason, including "not idle yet" with the time left, and "no matching rule".
- [ ] Tests cover a moved file, a not-idle file, an unfinished download, an unmatched file and a Learned-rule move.
- [ ] From the ticket 14 review (user decided): a Learned rule whose destination folder has become unusable is skipped silently by `run`; `why` explains that skip for a file the Learned rule would have moved.
