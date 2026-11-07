# 11: `search` finds files by current or original path

**What to build:** The user types `search invoice` and finds the file even after it was moved or renamed by a counter, by its current or original name or path. The developer hand-writes the SQL for this ticket.

**Blocked by:** 05 `run` moves files and records every move

**Status:** ready-for-agent

- [ ] Names and paths are normalized to one Unicode form before indexing and before querying, so accented names match regardless of how the disk stored them.
- [ ] Results show current path, original path, rule, and run, and print a notice that they reflect what Stowaway last saw.
- [ ] User input is treated as plain text (no search-syntax surprises); a query with punctuation or quotes does not error.
- [ ] The index is updated in the same transaction as the Move records.
- [ ] Tests cover: found by original name after a move, found by counter name, accented names, no results, and quote characters in the query.
