# 27: Record: a file's story and "a file foldaway moved"

**What to build:** `why`'s history (each Move by current or earlier path or name, fix chains joined, put back by Run N, needs review, unfinished, failed) and `fix`'s "is this a file foldaway moved, by which Move" come from the Record.

**Blocked by:** 25

**Status:** done

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Record. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [x] The fix-chain reconstruction moves from `why` into the Record; `why` prints exactly as today
- [x] `fix` asks the Record whether the file is one foldaway moved instead of combining raw rows with its own checks
- [x] Record tests cover a fix chain, an undone Move, a bare-name match with several stories, and a hard link not taken for the moved file
- [x] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [x] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

## Outcome (2026-12-06)

496/496 tests pass with sanitizers (490 before, plus 6 new Record tests in `tests/record_story_test.cpp`); 502/502 after merging ticket 26. No existing test file edited; command text, order within each stream and exit
statuses unchanged.

- **`FileLookup`** (`src/record.hpp`): what a story is looked up by. `FileLookup::by_name(name)` or
  `FileLookup::by_path(absolute)`; `matches(path)` compares names as a Mac disk does (`fold_name`) and, for a path,
  the folder above with links followed (`path_key`, private in `record.cpp`). Parsing what the user typed ("~/",
  relative from the working directory, trailing "/") stays in `why` (`read_target`), which also uses the same
  `FileLookup::matches` for the fresh Plan's items, so stories and Plan items are found by one match.
- **`Record::file_stories(const FileLookup&) -> std::vector<FileStory>`**, newest story first. `FileStory` is
  `std::vector<StoryMove>` oldest Move first; `StoryMove { run_id, run_kind, run_started_at, MoveRecord move }`. The
  fix-chain joining (a fix Move that counts as moved joins the latest earlier Move that counts as moved and ended where
  it started; no forks; a fix Move that did not happen stands alone) moved verbatim from `why_command.cpp`. Undo Runs'
  Moves are never steps: they show through `move.put_back_by`. Read from `Database::runs_newest_first`, so (as before)
  a Run none of whose Moves happened is not in any story.
- **`Record::move_that_left_it_here(const Filesystem&, path, const FileState&) -> std::optional<MoveOfFile>`**: fix's
  "is this a file foldaway moved, by which Move", moved verbatim from `fix_command.cpp`'s `classify` (newest done Move
  of a sort or fix Run with this disk and inode, still at its destination, in the same folder by identity, same name
  letter case aside). The Record takes the Filesystem as a parameter because the answer depends on the disk now; the
  Filesystem calls happen in the same order and number as before (fault-injection tests unchanged).
- **Deleted:** `why`'s `Target`, `Matcher`, `path_key`, `HistoryMove` and chain code; `fix`'s raw `done_moves_of_file`
  loop. `fix` keeps its own `same_file` (used by `name_on_disk` and the hold check); `record.cpp` has a private copy.
- **Left for later tickets:** `fix` still builds `Record(*database)` from its first and second looks' raw database
  (ticket 36 gives it its Session's Record; ticket 29 may move "which Move it fixes" into the Mover, which should call
  `move_that_left_it_here`). `Database::done_moves_of_file` and `Database::runs_newest_first` stay public (the Record forwards
  to them; after ticket 26 no command calls either directly).
