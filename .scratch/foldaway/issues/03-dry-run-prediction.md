# 03: Dry run prediction

**What to build:** A user runs `foldaway run --dry-run` and sees, for every file directly inside a Source folder, the rule that matched and the predicted destination, or the Skip reason. Nothing changes on disk or in the database. `unsorted` lists files no rule matches.

**Blocked by:** 02 Rules file and `rules check`

**Status:** ready-for-agent

- [ ] The Planner lists only files directly inside each Source folder; directories, symbolic links and app bundles are skipped with a stated reason; destination folders inside a Source folder are never re-sorted.
- [ ] Each line shows the file, the Rule (or Learned rule once it exists) and the predicted destination, or the Skip reason: no matching rule, wrong kind of item, or different disk.
- [ ] A name clash shows the `name (2).pdf` candidate the move would use; the real move (ticket 06) still finds the name by refusing to overwrite.
- [ ] The dry run changes no file and writes nothing to the database, and is not a Run.
- [ ] `unsorted` lists files no rule matches, with a count that says "1 file", not "1 files".
- [ ] Behaviour tests run the real binary on a temporary folder and rules file; the Planner takes the file system and the clock as inputs.
