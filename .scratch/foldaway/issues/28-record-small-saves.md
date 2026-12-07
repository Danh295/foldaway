# 28: Record: small saves; the database leaves the Session

**What to build:** The saves that never touch a file (resolve a review, keep or clear the Backlog cutoff, add or switch a Learned rule, save or clear the last error) are Record verbs next to the reads of the same facts, and no command reaches the database any more.

**Blocked by:** 26, 27

**Status:** done

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Record. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [x] Each save keeps today's Lock rules (resolve and Learned on/off without the Lock; Backlog, Learned-rule add and last error inside a locked Session)
- [x] The Session no longer hands out the raw database; only the Session, the Record and the Mover reach it
- [x] The run-safety and Learned-rule helpers emptied by this move are deleted
- [x] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [x] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

## Outcome (2026-12-06)

508/508 tests pass with sanitizers (502 before, plus 6 new Record tests in `tests/record_saves_test.cpp`). No existing
test file edited; command text, order within each stream and exit statuses unchanged.

- **Record saves** (`src/record.hpp`, beside the reads of the same facts; all throw `DatabaseError`, none touches a
  file): `resolve_review(move_id, at)`, `keep_backlog_cutoff(at)`, `clear_backlog_cutoff()`,
  `LearnedRuleAdded add_learned_rule(extension, destination, run_id, at)` (`{ id, switched_off }`),
  `std::optional<LearnedRuleSwitched> switch_learned_rule(id, on)` (`{ LearnedRule rule; switched_off }`, nothing for
  no such rule), and `save_last_error(lines, at)`: with no lines it forgets the last error (one verb, as the old
  `update_last_error` did). Saves are non-const members; reads stay const.
- **Lock rules kept by the callers, not by the type.** Every save is called where it was: `review resolve` and `rules
  learned on/off` through `UnlockedSession::record()`; the Backlog answer, the Learned-rule add and the last error
  inside the locked Session. Both Sessions hand out the same `Record`, so an unlocked Session *could* call a locked
  save. Splitting the two by type (e.g. an edits-only view for the unlocked Session) is left to ticket 32 (Record
  edits) or 37; nothing enforces it yet.
- **The Session no longer hands out the database.** `database()` is gone from both Sessions. New interim
  `Mover LockedSession::mover(const Planner&) const` makes the Mover over the Session's Filesystem, Clock and database;
  `run`, `undo`, `fix` and Recovery use it. Ticket 29 should reshape this one factory (no Planner for recover and undo),
  not add a second.
- **Callers moved:** `run` saves the last error through a local `save_last_error` lambda (same "could not save the last
  error" line on err, same false-means-not-written); `ask_backlog_at_start(Record, ...)` / `ask_backlog_again(Record,
  ...)` take the Record by value (a view); `fix` holds `std::optional<Record>` from each look instead of a
  `Database*` (its helpers `classify`, `held_for_review`, `refuse_if_held`, `enabled_rule_sending` take the Record).
- **Deleted:** `update_last_error` (run_safety), both Sessions' `database()`, every `Database*` in commands. No
  Learned-rule helper was emptied (`print_switched_off`, `describe_learned_rule` still render); `enabled_rule_sending`
  in `fix` stays as a read over the Record until ticket 36.
- **Database:** `runs_newest_first` and `done_moves_of_file` are now private with `friend class Record` (no command or
  test called them). The save methods stay public because existing tests call them directly.
- **Still outside Session, Record and Mover:** `Rules::add_learned_rules(Database&)`, a one-line forwarder kept only
  because `tests/rules_test.cpp` calls it; ticket 37 removes it.
