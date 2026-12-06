# 21: Unlocked Session for looking and Record edits

**What to build:** The looking commands (dry run, `why`, `unsorted`, `status`, `log`, `rules learned`) and the Record edits (`review resolve`, `rules learned on/off`) reach the Record only through an unlocked Session, which never takes the Lock and never creates anything.

**Blocked by:** 20

**Status:** done

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Session. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [x] An unlocked Session tells "no Record yet" apart from "the Record cannot be read"; each caller keeps today's behaviour for both (empty record, warn and carry on, or `foldaway: ...` and exit 1)
- [x] Opening still brings an older database's schema up to date, as today
- [x] `review resolve` and `rules learned on/off` still save without the Lock and without Recovery
- [x] Targeted Session tests: an unlocked Session never makes the data folder or the database; an unreadable database is reported as such
- [x] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [x] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

Note: Temporary step until ticket 28: raw database access through the Session.

## Outcome (2026-12-06)

440/440 tests pass with sanitizers (435 before, plus 5 new Session tests in `tests/unlocked_session_test.cpp`). No
existing test file edited; command text, order within each stream and exit statuses unchanged.

- **Unlocked Session** (`src/session.{hpp,cpp}`, beside `LockedSession`): `class UnlockedSession` with
  `static std::optional<UnlockedSession> open(const path& home)`. Nothing returned = "no Record yet" (no database;
  nothing made, not even the data folder). "The Record cannot be read" (cannot open, not a database, made by a newer
  foldaway) throws `SessionError` with kind `cannot_open_database` and the database's words, raw, in `what()`, the
  same text `DatabaseError` carried, so callers print it exactly as before. Opening still goes through
  `Database::open_existing`, so an older schema is brought up to date. It takes no Lock and runs no Recovery.
  Temporary `Database& database()` until ticket 28, as on the locked Session.
- **Callers moved:** the preview Plan (dry run and `why`'s Plan), `why`'s history, `unsorted`, `status`, `log`,
  `rules learned` (list and on/off) and `review resolve`. Each catches `SessionError` (opening) and `DatabaseError`
  (reads after opening) and keeps its own wording for both: warn and carry on (preview, `why`, `unsorted`) or
  `foldaway: ...` and exit 1 (`status`, `log`, `rules learned`, `review resolve`). Where the handling is more than
  one line it is a local `cannot_read` lambda shared by the two catches. Ticket 28, when reads stop throwing
  `DatabaseError` past the Record, can fold the two catches into one.
- **Deleted:** every `Database::open_existing` call outside the Session. `open_existing` itself stays as the
  database's opener, now called only by `session.cpp`.
- **Not done here, and no ticket names it yet:** the spec's Session section says the Session supplies the
  Filesystem (the real one for an unlocked Session) and takes the Clock as an input; the unlocked Session does neither
  yet (the natural home is the Looking tickets 30 and 31). The dry run, `why` and `unsorted` still make their own `RealFilesystem`/`SystemClock`, and
  `review resolve` still stamps with `SystemClock`. Those commands use the Filesystem before they open the Record
  (leaving out the data folder), so moving it onto the Session belongs with the report reshape, where the order of
  stderr lines can be kept on purpose.
