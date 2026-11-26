# 19: Search by old path (stretch)

**What to build:** `foldaway search <text>` finds a file by its current or any earlier name or path (Search history). Stretch: only if users ask.

**Blocked by:** 08 Undo

**Status:** needs-triage

- [ ] Names and paths are NFC-normalized so accented names match; user input is treated as plain text; document contents are not indexed.
- [ ] Results show current path, original path, rule and Run, and say they reflect what foldaway last saw.
- [ ] Works while a Run is going.
