# 04: Idle time

**What to build:** Only idle files are planned for a move. A file's idle time is the latest of when it was added, last changed and (if macOS knows) last opened. The Plan and the dry run say "not idle yet" with the time left for a file that matches a rule but is too new.

**Blocked by:** 03 Dry run prediction

**Status:** ready-for-agent

- [ ] Added time comes from the file system's date-added attribute, last opened from Spotlight's last-used date; a missing last-opened date is not an error and the other two decide. Output never claims last-opened was used when it was unknown.
- [ ] Idle time is a rule's own `idle_hours`, then the top-level `idle_hours`, then 24; 0 means as soon as the file is settled. A Learned rule uses the top-level value.
- [ ] The idle check happens after a rule matches: a matching but not-idle file waits and does not fall through to a later rule.
- [ ] Unit tests with a fixed clock and made-up dates cover each of added, changed and last opened being the latest, last opened missing, per-rule and top-level overrides, the boundary at exactly the idle time, and the wait-not-fall-through case.
- [ ] A test with a file whose copy kept an old modified date shows the added time still counts.
