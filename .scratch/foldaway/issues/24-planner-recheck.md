# 24: Planner owns the re-check before each rename

**What to build:** The Mover asks the Planner whether a Move is still valid just before its rename (still settled, still idle at the time of the check, folders unchanged, destination still usable), and `fix` checks its chosen folder through a Planner verb.

**Blocked by:** 23

**Status:** done

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Planner. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [x] The Planner offers a re-check of one Decision; the Mover no longer reads the Decision fields only it read before, and those fields become private to the Planner
- [x] The idle check is called only from the Planner; the re-check keeps using the time at the check
- [x] `fix` checks a chosen folder through the Planner without rebuilding the Source folders itself
- [x] The re-check and the folder check get direct Planner tests (today they are covered only through the Mover and `fix`)
- [x] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [x] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

## Outcome (2026-12-06)

480/480 tests pass with sanitizers (463 before, plus 17 new Planner tests in `tests/planner_recheck_test.cpp`, on a
real temporary folder with a hand-moved clock and settable file dates). No existing test file edited; command text,
order within each stream and exit statuses unchanged.

- **Re-check verb:** `std::optional<SkipReason> Planner::recheck(const Decision&, const RulesFile&, const
  SourceFolders&, const std::set<FolderIdentity>& made_this_run, RecheckDepth, std::string& detail) const`, with
  `enum class Planner::RecheckDepth { full, quick }`. It is `Mover::changed_since_plan` moved verbatim (same checks,
  same order, same detail words, the same Filesystem and Clock calls in the same sequence, `still_settled` asked
  twice). The idle part calls `idle_verdict(..., clock_.now())` directly, at the time of the check (not `check_idle`,
  which adds the Backlog and gives no detail for unreadable dates). The Mover passes its `source_folders_` (the Plan's)
  and `created_` (folders this Run made) in, through a local lambda in `move_one`. `changed_since_plan` and
  `Mover::Depth` are gone; `mover.cpp` no longer includes `idle.hpp`. `idle_verdict` is now called only from
  `planner.cpp` (and inside `idle.cpp` by `in_backlog`).
- **Intent verb:** `static std::optional<PlannedMove> Planner::intent(const Decision&, const RulesFile&)` gives the
  intent record's entry for a Decision that moves (paths, rule name, `frozen_rule` with `idle_hours_for`, the settled
  FileState; undo/fix fields empty), empty otherwise. `carry_out` uses it both to choose the moving Decisions and to
  build the `PlannedMove`s, so the Mover reads no re-check field. `planner.hpp` now includes `journal.hpp`.
- **Private fields:** `Decision`'s `settled_as`, `rule`, `source_folder_seen`, `destination_anchor` and
  `destination_anchor_seen` moved into `class SeenAtPlan` (private fields, `friend class Planner`), held as the public
  member `Decision::seen`. `Decision` stays an aggregate. Only `planner.cpp` reads or sets them.
- **fix's folder check:** `static std::optional<SkipReason> Planner::fix_folder_problem(const Filesystem&, const
  Clock&, home, const RulesFile&, file, folder, std::string& detail)`: data folder reserved, then the file's folder
  identity, its disk, each Source folder's identity, then `destination_problem`, the same order as before. It keeps
  fix's own Source-folder gathering (every path kept, existing or not), which differs from the Plan's (path only
  for a missing Source folder). `fix_command.cpp`'s `source_folders_of` and `Planner::for_folder_check` are deleted;
  the words (including "it is already in that folder") stay in `fix_command.cpp`.
- **Now private:** `destination_problem`, `nearest_existing_folder`, `ExistingFolder`. `still_settled` stays public
  only because `planner_test.cpp` calls it (ticket 37 may make it private).
- **Left for ticket 29:** `fix` still makes a plain `Planner(filesystem, clock)` just to construct the Mover (as undo
  and recovery do); `Mover::fix` never uses it. Ticket 29 ("recover and undo need no Planner") should drop it for
  fix too.
