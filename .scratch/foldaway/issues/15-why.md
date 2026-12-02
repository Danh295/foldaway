# 15: `why`

**What to build:** `foldaway why <path or name>` says which Rule (or Learned rule) moved a file, or why it was left alone.

**Blocked by:** 07 Receipt and `log`, 14 `fix` and Learned rules

**Status:** done

- [x] For a moved file: the rule, the Run and when, using the current or the original name.
  - Note: `src/why_command.*`. History comes from `Database::runs_newest_first` (no new SQL, no migration). A target holding a "/" is a path ("~/" expanded, relative from the working directory); otherwise a bare name. Names compare as a Mac disk does (`fold_name`, now public in `planner.hpp`); paths compare with the folder above's links followed.
    - Each story prints oldest Move first: Run, local time, original -> destination, `Rule "..."` or `moved by "foldaway fix"`. A fix chain is one story, joined where a fix Move starts at an earlier Move's destination, and is found by any of its paths. An undone Move says "put back by Run N"; needs-review, unfinished and failed Moves say so.
    - Several matches (a bare name) are all listed, newest story first. Nothing found prints a line on stderr and exits 1.
- [x] For a file left alone: the Skip reason, including "not idle yet" with the time left, and "no matching rule".
  - Note: a fresh Plan made by `preview_plan` in `src/cli.cpp`, shared with the dry run: the same Learned rules, needs-review holds, Backlog cutoff and reserved data folder, and the same readiness wait (up to 3 seconds). Each matching item prints its Skip reason, detail and Rule, or "the next Run would move it to ...". A file with history that is back in a Source folder gets both. Read only: no Lock, no recovery, never a database; a Source folder it cannot read is reported.
- [x] Tests cover a moved file, a not-idle file, an unfinished download, an unmatched file and a Learned-rule move.
  - Note: `tests/why_test.cpp` (16 tests) also covers the original name, a bare name, a fix chain (also after a fix whose outcome was unknown), an undone Move, a database it cannot read, needs review, in the Backlog, an unknown file, no database made, the Lock held, and an escaped name.
- [x] From the ticket 14 review (user decided): a Learned rule whose destination folder has become unusable is skipped silently by `run`; `why` explains that skip for a file the Learned rule would have moved.
  - Note: `run` already did this: no warning, no last error, exit 0. Its output and Receipt still list the file as left alone with the Skip reason and the Learned rule's name, like any other Skip. The test pins that. For a Learned rule whose Skip reason says the destination cannot be used (not a folder, different disk, cannot be checked, foldaway's data folder, a Source folder, already in its destination), `why` names the Learned rule and its folder, and prints `foldaway rules learned off N`.

## Outcome (2026-12-02)

Merged into local main with tickets 13 and 14, 402/402 tests pass with sanitizers on a clean build. /code-review medium ran twice (Codex retired). `why` and the dry run share one preview Plan (Learned rules, needs-review holds, Backlog cutoff, reserved data folder). User decisions: a Learned rule with an unusable folder stays listed as "destination is not a folder" in `run` and the Receipt (no warning, exit 0), and `why` names it with `foldaway rules learned off N`; `why` keeps the readiness wait so it says exactly what `run` would decide.
