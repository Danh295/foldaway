# 25: Record: typed reads for status, review, holds, Learned rules and the Backlog

**What to build:** A Record module answers `status`, `review resolve`'s lookup, the needs-review holds, the Learned rules and the Backlog cutoff in glossary words with typed Move states and Run kinds; Rules and the Planner read through it, and stored Skip-reason text is matched only inside it.

**Blocked by:** 23

**Status:** done

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Record. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [x] Move state, Run kind and Run state leave the Record as enumerations (the unused Move-state type is used); no caller compares state strings
- [x] The "move failed" match on stored reason text happens only inside the Record; no schema change
- [x] "What counts as moved" (done or undone) is defined once in the Record
- [x] Rules and the Planner get Learned rules, holds and the Backlog cutoff from the Record
- [x] Record tests cover the typed reads and the reason-text match, including a reason with a detail in brackets
- [x] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [x] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

## Outcome (2026-12-06)

473/473 tests pass with sanitizers (463 before, plus 10 new Record tests in `tests/record_test.cpp`). No existing test
file edited; command text, order within each stream and exit statuses unchanged.

- **Typed values** (`src/journal.hpp`): new `enum class RunState { running, finished, interrupted }`; `MoveState` (unused
  before) is now used. `constexpr std::string_view word(RunKind | RunState | MoveState)` gives each value's stored
  spelling, which is also what the CLI prints (`"needs_review"` keeps its underscore: `review resolve` prints it). The
  read structs are typed: `MoveRecord::state`, `RunRecord::kind`/`state`, `ReviewMove::state`, and
  `ReviewMove::reversed_state` (now `optional<MoveState>`, set exactly when `reversed_run` is), and
  `Database::StatusRecord::LastRun::kind`/`state`; `Database::run_kind` returns `optional<RunKind>`. The text-to-enum
  step is in `database.cpp` (`run_kind_from`, `run_state_from`, `move_state_from`; an unknown word throws
  `DatabaseError`, unreachable under the schema's CHECKs). The database is the Record's private adapter, so the
  enumerations leave the Record. No schema change. No file outside `database.cpp` compares a state or kind string.
- **Record module** (`src/record.{hpp,cpp}`): `class Record`, a non-owning view over the database (`explicit
  Record(Database&)`), handed out by `LockedSession::record()` and `UnlockedSession::record()`. Reads (all throw
  `DatabaseError`): `StatusFacts status()` (the status read in one transaction, then the Backlog cutoff, as before;
  `StatusFacts { optional<LastRun> last_run; optional<LastError> last_error; vector<MoveRecord> needs_review;
  optional<Time> backlog_cutoff; }`, with `LastRun::failed_moves` holding only the move failures),
  `move_for_review(id)`, `holds()` (was `paths_needing_review`), `learned_rules()`, `enabled_learned_rules()`,
  `learned_rules_added_by(run)`, `backlog_cutoff()`, `run_kind(run)`, `latest_undoable_run()`.
- **One definition each:** `constexpr bool counts_as_moved(MoveState)` (done or undone), used by the Receipt and `why`;
  `bool is_move_failure(const std::string& reason)` ("move failed" alone or followed by " ("; same match as before,
  with no closing-bracket check), used only in `record.cpp`. The SQL in `Database::status` still selects the last Run
  with `state IN ('done', 'undone')` and the same reason match, since the status read stays one transaction. That SQL
  is inside the Record's private adapter, and `record.cpp` passes it the words.
- **Callers moved:** `status` renders `StatusFacts`. `review resolve` looks up through the Record (and still resolves
  through `session->database()` until ticket 28). `undo` gets the Run kind and latest undoable Run, and
  `print_learned_rules_kept(const Record&, ...)`, from the Record. `rules learned` lists through the Record (switching
  is still the database's, until 28). `Rules::add_learned_rules(const Record&)` reads `enabled_learned_rules()`. The
  Planner purposes take the holds, the Learned rules and the Backlog cutoff from `session.record()`. `unsorted` adds
  Learned rules through the Record. `fix`'s hold check and "a Learned rule already sends this" go through
  `Record(*database)` (until ticket 36 gives `fix` its Session's Record). `ask_backlog_again` reads the cutoff through
  `Record(database)` (until ticket 35). The Receipt and `why` only swap
  string compares for enums and `counts_as_moved`: their facts and stories move in tickets 26 and 27.
- **Kept on purpose:** `Rules::add_learned_rules(Database&)`, a one-line forwarder kept only because
  `tests/rules_test.cpp` calls it (ticket 37 may remove it once tests can change). `Database::latest_undoable_run`,
  `paths_needing_review` etc. stay public, because the Record forwards to them and `recovery_test.cpp` calls
  `latest_undoable_run`. `review_resolve_hint` stays in `review_command` (the Planner purposes still include it for
  the hold detail).
- **Still on the raw database (later tickets):** `runs_newest_first` for `log` and `why` (26, 27),
  `done_moves_of_file` in `fix` (27), every save (28), and the Mover (29).
