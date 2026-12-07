# 37: Contract: remove what the reshape left behind

**What to build:** Nothing from the old shape remains: no command reaches the database, no leftover helper module exists only to group code used near the start of a command, and a boundary test keeps it that way.

**Blocked by:** 31, 32, 34, 35, 36

**Status:** done

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Absorbed cleanups; Further Notes. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [x] The existing source-text boundary test also checks that only the Session, the Record and the Mover reach the database, and that no command module reads standard input or writes to an output stream
- [x] Any helper module left empty or grab-bag by tickets 19-36 is folded or deleted; small header grab-bags are split by concept
- [x] CLAUDE.md's module list matches the new modules
- [x] Every existing test passes, with sanitizers, and no existing assertion is weakened (this ticket extends the boundary test); command text, order within stdout and within stderr, and exit statuses are unchanged
- [x] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

## Outcome (2026-12-06)

593/593 tests pass with sanitizers. `tests/boundaries_test.cpp` gained two checks: only `database`, `session`,
`record` and `mover*` files may include `database.hpp` or name the `Database` class (`DatabaseError` is another word,
so catching a Record read's error is fine); and no command module (`looking*`, `tidying*`, `record_edits*`, but not
their `*_text` renderers) names `std::cin/cout/cerr/clog/istream/ostream/iostream/getline`, includes a stream header or
calls printf-style I/O. The stream check passed on first run; it was proved able to fail before being kept. A list of
the expected command files stops a rename from leaving it checking nothing.

Decisions:
- `Time` (the Record's time point), `LastError` and `DatabaseError` moved from `database.hpp` to `journal.hpp`.
  `Database::Time` stays as an alias (existing tests spell it). `record.hpp` forward-declares `Database` instead of
  including it, so modules that include the Record no longer see the Database at all.
- `Record(Database&)` is no longer `explicit`, and `Rules::add_learned_rules(Database&)` is gone:
  `tests/rules_test.cpp` passes a `Database` and it now converts to a `Record`. Safe because the boundary test stops
  any src file outside the Session, the Record and the Mover from naming `Database`.
- `skip_counts` moved from receipt.cpp into mover.cpp (private; its only caller is finish_run). `receipt.{hpp,cpp}` ->
  `receipt_text.{hpp,cpp}` (print_receipt, kReceiptNamesShown).
- `learned_rule_name` moved into rules.cpp (private). `learned_rules.{hpp,cpp}` -> `learned_rules_text.{hpp,cpp}`
  (describe_learned_rule, print_switched_off).
- One `print_left_alone(source, reason, detail, rule_name, out)` in looking_text.hpp; tidying_text's copy is gone.
- One `same_file(optional<FileState>, FileState)` beside FileState in filesystem.hpp; record.cpp's and
  tidying_fix.cpp's copies are gone.
- CLAUDE.md's module list now names the command groups, Session, Rules, Planner, Record, Mover, Database, Filesystem,
  Lock, Hooks, the CLI adapter's `*_text` renderers and the text kit.

Kept on purpose (existing tests call them, and they may not change):
- `run_safety.{hpp,cpp}`: what remains is one concept, the words for a Source folder that could not be read
  (source_problem_text/message/lines). `tests/safety_unit_test.cpp` includes `run_safety.hpp`, so it keeps its name.
- Planner setters, its 3-argument constructor and `still_settled`; the hand-made public Mover constructors and
  `carry_out(plan, rules)`; the `Planner::intent/recheck` overloads that take rules; `fix_folder_problem`'s Clock.
- `tests/harness.hpp`'s top comment still points at src/fault_filesystem.hpp for hook variables (now src/hooks.hpp).
- `UndoReport::not_started` vs RunReport's `record_unreadable/intent_not_saved` naming is left as is.
- tidying.cpp's timer before-setup check looks for the rules file and data folder on disk (not the database): the
  spec keeps that case inside the Run command.
- `paths.hpp` still holds both file locations and display_path/tilde_path (tests include it); not split.

## Review fixes (2026-12-06)

From the code review of `core-reshape` (since 1485369), on branch `review-fixes`:
- **fix and a failed Learned-rules read.** The look still reads them under its Lock, but a failure no longer ends the
  look: it is kept in `FixLook::learned_error`, the questions go on, and `fix_folder` reports it as
  `FixFolder::Ended::record_unreadable` once the folder typed has been checked (only for a file with an extension), as
  before the reshape: the identity line, "Where should it go?", any folder error first, then "foldaway: ...; nothing
  was moved." and exit 1. Pinned by `tests/fix_learned_read_test.cpp` (binary and in-process; the read is made to fail
  by dropping the `learned_rules` table; `tests/CMakeLists.txt` changed only to list the new file). This reverses
  ticket 36's "timing nuance": the read stays in the look, but its failure now shows after the folder question.
- **Unknown stored words.** Left throwing, as ticket 25 decided; checked again: migration 1's CHECKs allow only the known words in `runs.kind`,
  `runs.state` and `moves.state`; no later migration touches those columns (they only add columns and tables), and
  foldaway never turns the checks off. `move_for_review`'s reversed state is read only when the joined Move exists, so
  it is never the empty `coalesce`. An unknown word can only come from a database edited outside foldaway with the
  checks off, which the error calls damaged.
- **Long line.** `receipt_text.cpp`'s Rule group line wrapped. The other lines over 120 in src/ predate the branch.
- **Glossary.** New **Session** entry (the only way a command reaches the Record; locked or unlocked; not a Run); Run's
  _Avoid_ line now says "session" belongs to the Session.
- **Escaped once.** `tidying_text.cpp` checked against the old `cli.cpp` and `undo_command.cpp`: each name goes through
  `printable` once, paths through `display_path`, and `describe(UndoSkip)` is fixed words, as before. No change.

Later (2026-12-06, after the second review, user decision: simplify where it helps the architecture): the hand-made
Mover constructor, `carry_out(plan, rules)` and the `Planner::intent/recheck` overloads that take rules are gone, so
the Mover comes only from a locked Session. `mover_test` and `recovery_test` changed their setup only (a locked
Session instead of a hand-made Mover; no assertion changed). Still left for existing tests: the Planner setters, its
3-argument constructor, `still_settled`, `fix_folder_problem`'s Clock. Left by choice: `fix` reads Learned rules in its
look, so one switched off while the folder question waits can still be named as "already sends there".
