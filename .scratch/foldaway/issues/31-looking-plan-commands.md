# 31: Looking II: dry run, why and unsorted as reports

**What to build:** The dry run, `why` and `unsorted` are Looking commands that return reports (the Plan's Decisions, a file's stories plus its current Decision, the Unsorted files), rendered by the CLI as today.

**Blocked by:** 30

**Status:** done

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Command groups. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [x] `why` no longer filters while printing; its report holds the matches, and the CLI's "no record" / "cannot be read" messages and exit status come from report facts
- [x] Source folders that could not be read are report facts, printed on stderr as today
- [x] Seam tests for each command, following ticket 30's pattern
- [x] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [x] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

## Outcome (2026-12-06)

539/539 pass with sanitizers after merging core-reshape (520 before this ticket, plus 11 new Looking tests in
`tests/looking_plan_test.cpp`). No existing test file was edited. Command text, order within stdout and within stderr,
and exit statuses are unchanged.

- **Looking commands** (`src/looking.{hpp,cpp}`):
  - `looking::dry_run(home, Rules&, const Clock&, const Hooks&) -> DryRunReport { left_out, warning, Plan plan }`
  - `looking::unsorted(home, Rules&, const Clock&) -> UnsortedReport { left_out, learned_rules_unreadable,
    files, problems }`
  - `looking::why(home, Rules&, target, const Clock&, const Hooks&) -> WhyReport { left_out, warning,
    history_unreadable, stories, items, problems; found() }`, where
    `WhyItem { Decision decision; optional<LearnedRule> stuck_learned_rule; }`.
- **Rules come from the CLI.** The CLI reads the Rules with `read_rules`, which prints the read notices and problems,
  and exits 1 when they cannot be used. Then it passes `Rules&` to the command. The command leaves out the data folder
  (its notices go in `left_out`, which the CLI prints with `print_rules_notices`), adds the Learned rules and plans.
  Ticket 33 may fold read, leave-out and learned into one call.
- **These three never throw `RecordUnreadable`.** A Record that cannot be read is a field in the report (`warning`,
  `learned_rules_unreadable`, `history_unreadable`, all raw database words), and the command goes on. `why` still opens
  the Record twice, once for the preview's holds and Learned rules and once for the stories, so both lines can appear.
- **`why` no longer filters while printing.** `items` holds only the matching items. The stuck-Learned-rule decision
  (`unusable_destination` plus `rule_named`) is made in the command, so the printer only renders. The "no record" and
  "cannot be read" lines and the exit status come from `found()` and `history_unreadable`.
- **Source folders that could not be read** are report facts (`plan.problems`, or `problems`), printed on stderr by the
  renderer with `print_source_problems`.
- **Filesystem and Clock (the item handed over from tickets 21 and 30), closed here:**
  - `static const Filesystem& UnlockedSession::filesystem()` is the real disk, never the one test builds can steer.
    It is static because a Looking command plans even when there is no Record, and then `open()` gives no Session.
    `RealFilesystem` holds no state.
  - The Clock is an input to each command: the CLI passes `SystemClock` and the tests pass `QuickClock`.
  - `UnlockedSession::open(home)` and `Planner::preview(home, rules, fs, clock, hooks, who)` keep their signatures,
    because existing tests call them.
- **CLI adapter:** `cli.cpp`'s `look` now returns `exit_status(report)`. That is one overload per report, in one place:
  0 for status, log and rules learned; 1 when a folder could not be read for the dry run and unsorted; 1 when nothing
  was found for `why`.
  - The renderers live in `src/looking_text.{hpp,cpp}`: `print_dry_run`, `print_unsorted` and `print_why`.
  - `print_left_alone` and `print_source_problems` are there too, and `run`'s text uses both. `report_source_problems`
    in cli.cpp now calls `print_source_problems`.
- **Deleted:** `why_command.{hpp,cpp}`, and `cli.cpp`'s old `dry_run` and `unsorted` bodies. The thin `dry_run` and
  `unsorted` wrappers that read the Rules and call `look` stay. No later ticket needs to delete anything for this one.

