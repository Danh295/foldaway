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
