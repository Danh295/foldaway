# 03: `run --dry-run` prints the prediction

**What to build:** The user runs `run --dry-run` and sees, for every item directly inside each source folder, either the rule and the predicted destination or the reason it would be skipped. Nothing on disk or in any database changes. The real file-listing capability enters as the Filesystem module's real adapter, which the Planner receives as an input.

**Blocked by:** 02 Rules file and `rules check`

**Status:** ready-for-agent

- [ ] Only items directly inside a source folder are considered; subfolder contents are never listed.
- [ ] Directories, symbolic links, and app bundles are skipped with a stated reason; no-match files are reported as such; a destination on a different disk is reported as a skip with that reason.
- [ ] Destination folders that sit inside a source folder are never treated as candidates.
- [ ] A name clash at the destination is predicted with the counter name that would be used.
- [ ] The dry run creates no files or folders, and no database is created or changed; a test asserts the folder tree and database location are byte-for-byte unchanged afterwards.
- [ ] An unreadable source folder produces a clear access-denied message, never an empty result.
