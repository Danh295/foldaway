# 04: Idle time

**What to build:** Only idle files are planned for a move. A file's idle time is the latest of when it was added, last changed and (if macOS knows) last opened. The Plan and the dry run say "not idle yet" with the time left for a file that matches a rule but is too new.

**Blocked by:** 03 Dry run prediction

**Status:** done

- [x] Added time comes from the file system's date-added attribute, last opened from Spotlight's last-used date; a missing last-opened date is not an error and the other two decide. Output never claims last-opened was used when it was unknown.
- [x] Idle time is a rule's own `idle_hours`, then the top-level `idle_hours`, then 24; 0 means as soon as the file is settled. A Learned rule uses the top-level value.
- [x] The idle check happens after a rule matches: a matching but not-idle file waits and does not fall through to a later rule.
- [x] Unit tests with a fixed clock and made-up dates cover each of added, changed and last opened being the latest, last opened missing, per-rule and top-level overrides, the boundary at exactly the idle time, and the wait-not-fall-through case.
- [x] A test with a file whose copy kept an old modified date shows the added time still counts.

## Outcome (2026-11-26)

Merged into local main, 103/103 tests pass with sanitizers. Codex and /code-review medium were run on every round; clear findings were fixed. Decisions made with the user: last-opened comes from Spotlight with a guard against its modified-date fallback; a date in the future (more than 5 minutes ahead) gets the Skip reason "date is in the future" unless idle time is 0; on a disk with no added date the status-change time stands in for it, and the gap is accepted: on exFAT and FAT it equals the modified time, so a copy that kept an old modified date can look idle at once (document in the README); `unsorted` stops after the rule match so it stays fast. Skip-reason order: destination problems come before "not idle yet".
