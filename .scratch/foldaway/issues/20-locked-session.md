# 20: Locked Session for the commands that change files

**What to build:** `run`, `start`, `undo` and `fix` reach foldaway's Record only through a locked Session, which takes the Lock, opens the database and runs Recovery first, and hands back what Recovery found as a value that the CLI prints exactly as today.

**Blocked by:** 19

**Status:** done

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Session; Ground rules (failure rule); Testing Decisions. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [x] A locked Session either creates (data folder and database: `run`, `start`, `fix`'s second look) or opens only if a Record exists (`undo`, `fix`'s first look), in which case with no database it makes nothing, takes no Lock and says so
- [x] Taking the Lock can give up quietly (timer Run) or with today's message; a Lock that cannot be opened and Recovery that cannot be saved are before-anything errors
- [x] Recovery's outcome (settled Runs, each Move found moved / not moved / needs review, and whether any needs review) is a value; the CLI renders today's lines from it
- [x] `fix` still takes the Lock twice, letting it go while the user answers; `start` still holds it through the Backlog question
- [x] The in-process test fixture exists: a temp home folder and a Session built with the test Filesystem and Clock; targeted Session tests cover Lock held (quiet and loud), Recovery first, open-only-if-exists making nothing
- [x] Today's command-setup helpers for the Lock, opening and recovering are deleted
- [x] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [x] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

Note: Temporary step until ticket 28: the Session may hand out the raw database so callers not yet moved keep working.

## Outcome (2026-12-06)

435/435 tests pass with sanitizers (427 before, plus 8 new Session tests). No existing test file edited; command
text, order within each stream and exit statuses unchanged.

- **Locked Session** (`src/session.{hpp,cpp}`): `class LockedSession` with `enum class IfNoRecord { create,
  open_only_if_exists }`, `enum class WhenHeld { give_up_quietly, refuse }`, `enum class NotOpened { held, no_record }`.
  Opened in three steps because today's orders need a gap between them:
  `static variant<LockedSession, NotOpened> take(home, IfNoRecord, WhenHeld, Filesystem&, const Clock&)` (makes the
  data folder, or with open-only-if-exists returns `no_record` before making anything or trying the Lock; then takes
  the Lock), `bool open_record()` (false = no database under open-only-if-exists), `const RecoveryOutcome& recover()`.
  `static open(...)` does all three (used by `undo` and both of `fix`'s looks). `recovery()` keeps the outcome as a
  value; `filesystem()`, `clock()`; temporary `Database& database()` (until ticket 28) and `let_lock_go()` (until
  ticket 36: `fix`'s first look lets the Lock go but still reads the database for "a Learned rule already sends
  this"). The Lock is held until the Session ends; callers `reset()` their `optional<LockedSession>` where they used
  to reset the Lock (`run` before the banner, `start` before the timer advice).
- **Before-anything errors** are one exception, `SessionError` with `Kind { cannot_make_folder, cannot_open_lock,
  lock_held, cannot_open_database, cannot_save_recovery }` and the raw detail in `what()`. Giving up quietly is not an
  error (`NotOpened::held`); `refuse` throws `lock_held`.
- **CLI wording** (`src/session_report.{hpp,cpp}`): `session_error_line(SessionError, home)` gives today's exact line
  per kind; `print_recovery(RecoveryOutcome, home, out)` prints today's "Run N stopped part way" lines. Shared by
  `cli.cpp`, `undo_command.cpp`, `fix_command.cpp`; later command-group tickets render reports through these.
- **Orders kept on purpose:** the timer Run does take → open_record → read rules (save the last error and stop) →
  leave out the data folder → recover; the manual Run the same without the rules step. `start` does take → make/read
  the rules file → open_record, and **never calls `recover()`**: `start` ran no Recovery before this ticket, so adding
  it would be a behaviour change. The "What to build" line's "runs Recovery first" therefore holds for `run`, `undo`
  and `fix` only; `start` reaches the Record through a locked Session that skips step 3. A later ticket (35) may add
  it only as an agreed behaviour change. Ticket 29 should make the Mover only from a Session that has recovered (start
  makes none).
- **Filesystem:** passed in by the caller. `run`, `undo`, `fix` pass the command Filesystem (`command_filesystem`);
  `start` passes a `RealFilesystem`, so `FOLDAWAY_TEST_DENY_FOLDER` still reaches only `run`, `undo` and `fix`.
  Recovery still makes a throwaway Planner for the Mover (until ticket 29) but now uses the Session's Clock.
- **In-process fixture** (`tests/session_fixture.hpp`): `session_fixture::World { harness::Sandbox home;
  FaultFilesystem filesystem; QuickClock clock; }` (the sandbox used in-process as the home folder). Tests in
  `tests/session_test.cpp`.
- **Deleted:** `take_command_lock`, `open_command_database`, `recover_first`, `IfNoDatabase`. Kept:
  `hold_files_needing_review` in `command_setup.{hpp,cpp}` (still used by the preview, `run` and `start`); ticket 23
  deletes it with the file.
