# 36: Questions: fix as look and do

**What to build:** `fix` is split into a look call (its own locked Session: Recovery, refuse if held for review, where the file is, whether "from now on" may be offered) and a do call (a second locked Session that re-checks nothing changed, moves the file and adds the Learned rule); the CLI asks with today's prompts.

**Blocked by:** 33

**Status:** done

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Questions. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [x] The Lock is let go between look and do, as today
- [x] "Changed while you answered", "held for review", "not moved by foldaway and not in a Source folder" and folder problems are outcomes the CLI words as today
- [x] The Learned rule is checked again inside the second Session before it is added, as today
- [x] Seam tests cover a file foldaway moved, a file in a Source folder, a change between look and do, and learning a rule
- [x] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [x] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

## Outcome (2026-12-06)

591/591 tests pass with sanitizers after merging tickets 34 and 35 (8 new in `tests/tidying_fix_test.cpp`). No existing test
file edited; command text, order within each stream and exit statuses unchanged (the 30 `fix_test` binary tests).

- **Three calls, not two** (`src/tidying_fix.{hpp,cpp}`, `namespace tidying`). The "from now on" offer depends on the
  folder, which is typed after the look, so the folder check sits between look and do:
  - `fix_look(home, const Rules&, file, Filesystem&, const Clock&) -> FixLook`: the "no file" check and the disk's
    spelling of the name before any Session; then its own locked Session (open only if a Record exists, refuse if
    held), Recovery, held-for-review, where the file is. The Lock is let go when it returns. `FixLook::Ended {
    moved_by_foldaway, in_source, no_file, session_failed, record_unreadable, held_for_review, elsewhere }`, plus
    `path`, `recovery`, `session_error`, `database_error`, `held_by`, `move` (MoveOfFile), and for the questions
    `identity` (FileState), `extension`, `learned_for_extension`; `may_ask()`.
  - `fix_folder(home, const Rules&, const FixLook&, typed, const Filesystem&, const Clock&) -> FixFolder`: opens no
    Session. `Ended { usable, not_usable, cannot_go_there }` (`problem` SkipReason + `detail`, through
    `Planner::fix_folder_problem`) and `Offer { none, rules_file_covers, learned_rule_sends, ask }`.
  - `fix(home, const Rules&, const FixLook&, folder, bool learn, Filesystem&, const Clock&) -> FixReport`: second
    locked Session (creates), Recovery, then re-checks held / unchanged (identity, place, same Move) / folder, the
    Mover's `fix`, then the Learned rule looked at again under the Lock. `Ended { tried, session_failed,
    held_for_review, changed_while_answered, cannot_go_there, record_unreadable }`, `Learning { not_asked,
    already_sent, added, not_saved }`, `learned_rule`, `switched_off`, `learning_error`, `outcome` (FixOutcome).
- **One timing nuance:** the enabled Learned rules for the file's extension are read in the look (under the Lock) as a
  snapshot, instead of from the first look's still-open database after the Lock was let go. So a rule another fix adds
  while the user types the folder is seen only by the do call's re-check (which prints "already sends" as today), and
  a database read failure for them shows before the folder question instead of after. No deterministic test's text
  changes. This removed `LockedSession::let_lock_go` (no test used it).
- **Endings are report kinds** (ticket 33 decision), each carrying Recovery's outcome.
- **CLI adapter:** `src/tidying_fix_text.{hpp,cpp}`: `print_fix_look`, `print_fix_folder`, `print_fix` (text moved
  verbatim; "it is already in that folder" is rendering). `cli.cpp`: `run_fix` asks with today's prompts between the
  calls; `fix_exit_status(look, report)` is the one place for fix's exit rule (0 only when moved, record and Learned rule
  saved, and neither look's Recovery flagged a Move). The fix callback still reads the Rules and leaves out the data
  folder with the real disk, as before.
- **Deleted:** `src/fix_command.{hpp,cpp}`, `LockedSession::let_lock_go`. `tidying_fix.cpp` keeps its own `same_file`
  (Record has a private one too): ticket 37 may share it.

Later (2026-12-06): the code review found that the Learned-rules read moving into the look also dropped the identity line and the folder prompt when that read fails. The review fixes reversed it: the failure is kept in the look and reported by the folder check, after the folder checks, as before. See "Review fixes" in 37-contract-cleanup.md.
