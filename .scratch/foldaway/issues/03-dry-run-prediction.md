# 03: Dry run prediction

**What to build:** A user runs `foldaway run --dry-run` and sees, for every file directly inside a Source folder, the rule that matched and the predicted destination, or the Skip reason. Nothing changes on disk or in the database. `unsorted` lists files no rule matches.

**Blocked by:** 02 Rules file and `rules check`

**Status:** done

- [x] The Planner lists only files directly inside each Source folder; directories, symbolic links and app bundles are skipped with a stated reason; destination folders inside a Source folder are never re-sorted.
- [x] Each line shows the file, the Rule (or Learned rule once it exists) and the predicted destination, or the Skip reason: no matching rule, wrong kind of item, or different disk.
- [x] A name clash shows the `name (2).pdf` candidate the move would use; the real move (ticket 06) still finds the name by refusing to overwrite.
- [x] The dry run changes no file and writes nothing to the database, and is not a Run.
- [x] `unsorted` lists files no rule matches, with a count that says "1 file", not "1 files".
- [x] Behaviour tests run the real binary on a temporary folder and rules file; the Planner takes the file system and the clock as inputs.

## Outcome (2026-11-26)

Merged into local main, 67/67 tests pass with sanitizers. Codex ran 7 times and /code-review medium 5 times; clear findings were fixed with tests. Decisions made with the user: Finder files (`.DS_Store`, `.localized`, `Icon\r`) are excluded; new Skip reasons "already in its destination folder" and "destination is not a folder"; `rules check` rejects a destination that is also a Source folder (compared ignoring letter case); a dry run with no rules file uses the defaults in memory and writes nothing. Open edge cases moved to ticket 09.
