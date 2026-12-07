# 30: Looking I: status, log and rules learned as reports

**What to build:** `status`, `log` and `rules learned` are Looking commands that return reports through an unlocked Session; the CLI renders them as today. This ticket sets the pattern (report, CLI rendering, exit status in the CLI adapter, in-process seam tests) the later command tickets follow.

**Blocked by:** 28

**Status:** done

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Command groups; CLI adapter; Testing Decisions. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [x] The three commands take no output streams; the CLI adapter renders their reports and decides their exit status
- [x] `status`'s timer and rules-file facts are gathered by the command, not by its printer
- [x] In-process seam tests call Looking with the test fixture and check report values
- [x] The pattern is written down briefly in the module's interface comment for later tickets
- [x] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [x] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

## Outcome (2026-12-06)

520/520 tests pass with sanitizers (508 before, plus 12 new Looking tests in `tests/looking_test.cpp`). No existing
test file edited; command text, order within each stream and exit statuses unchanged.

- **Looking module** (`src/looking.{hpp,cpp}`): `looking::status(home, launchctl) -> StatusReport`,
  `looking::log(home) -> LogReport`, `looking::learned_rules(home) -> LearnedRulesReport`. Each opens an unlocked
  Session itself (no Session parameter: the inputs stay plain). `StatusReport { ServiceState timer;
  optional<path> no_rules_file; StatusFacts record; }`, `LogReport { vector<ReceiptFacts> receipts; }`,
  `LearnedRulesReport { vector<LearnedRule> rules; }`. "No Record yet" gives the report an empty Record would give.
- **Error before anything is touched:** `RecordUnreadable` (a `runtime_error`, raw words in `what()`), which folds
  `SessionError` from opening and `DatabaseError` from reads into one type. Later Looking commands (ticket 31) should
  reuse it, not add another.
- **status's facts are gathered by the command:** the Record first, then the rules file (`no_rules_file`, already left
  out when the last error says "No rules file yet at "), then the timer, the same order as before. The rules-file check
  still calls `std::filesystem::symlink_status` directly. `Filesystem::exists` follows links and folds letter case, so
  switching to it could change what status says.
- **CLI adapter:** `src/looking_text.{hpp,cpp}` holds `print_status`, `print_log` and `print_learned_rules`. They only
  render, and their text was moved verbatim. In `cli.cpp`, the `look(look_up, render, err)` template is the one place
  a Looking command's exit status is decided: 0, or 1 with `foldaway: <escaped words>` on err and nothing on out.
- **The pattern** is written in `looking.hpp`'s top comment for tickets 31 to 36.
- **Seam tests** use `session_fixture::World` for its temp home only. These three commands need no Filesystem or
  Clock.
- **Deleted:** `status_command.{hpp,cpp}`, `cli.cpp`'s `log`, and the list half of `rules_learned_command`.
- **Kept for later:** `rules learned on/off` is now `switch_learned_rule_command(home, LearnedSwitch, out, err)` in
  `learned_rules.cpp`, a Record edit that ticket 32 reshapes into a report.
- **Text kit:** this ticket took the orchestrator's "display_path vs tilde_path" item. The choice already lived in
  `paths.hpp`; `text.hpp` now points to it. No code moved.
- **Still open, for ticket 31:** the unlocked Session still does not supply the Filesystem or take the Clock. The dry
  run, `why` and `unsorted` are where those matter.
