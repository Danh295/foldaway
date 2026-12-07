# 22: Rules module: the Rules for each purpose

**What to build:** Every command gets its Rules from one call per purpose (Run / fix, preview, check / setup) that applies the missing-file policy, leaves out foldaway's own data folder, adds enabled Learned rules last where today's commands do, and returns problems and notices as values the CLI formats as today.

**Blocked by:** 21

**Status:** done

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Rules. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [x] Run / fix: no rules file means refuse; preview: default Rules in memory with today's notice; check / setup: create the default file, and check also reports a destination inside foldaway's data folder
- [x] Every purpose leaves out a Source folder that is foldaway's own data folder, with today's warning
- [x] Learned rules are added after the user's Rules for Run, preview and setup only; `rules check` and `fix` stay as today
- [x] Problems come back in file order; a timer Run also gets them as plain lines to save as the last error
- [x] A Rule carries a tag saying whether it came from the rules file or is a Learned rule (and which)
- [x] In-process Rules tests cover each purpose, problem order and the data-folder rules; the CLI's rule loading and leave-out helpers are deleted
- [x] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [x] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

Note: Learned rules are read through the Session's temporary raw database until ticket 25.

## Outcome (2026-12-06)

455/455 tests pass with sanitizers (440 before, plus 15 new Rules tests in `tests/rules_test.cpp`). No existing test
file edited; command text, order within each stream and exit statuses unchanged.

- **Rules module** (`src/rules.{hpp,cpp}`): `enum class RulesPurpose { run, fix, preview, check, setup }`, `struct
  RulesNotice { Kind kind; path path; }` with `Kind { created_default_file, using_default_rules,
  data_folder_left_out }`, `std::string no_rules_file_text(path)` (also used by the timer's before-setup line), and
  `class Rules`. The purpose is fixed when reading, and the module works in three steps because today's commands do
  things in between (a Run takes the Lock, which may make the data folder, before leaving it out; the Learned rules
  need the database, which is opened only once the rules file is known to be usable, so an unusable rules file still
  makes or migrates nothing):
  1. `static Rules read(home, RulesPurpose)`: never throws. Run and fix refuse a missing file (one problem line);
     preview uses the default Rules in memory with a `using_default_rules` notice and writes nothing; check and setup
     make the default file if missing (`created_default_file` notice, never replacing one; a failure to make it is one
     problem line, the system's words) and add a problem for a destination at or below the data folder.
     `usable()`, `problems()` (plain lines, not escaped: the per-problem lines then the count line, today's text),
     `notices()`, `file()` (const `RulesFile&`), `purpose()`.
  2. `std::vector<RulesNotice> leave_out_own_data_folder(const Filesystem&)`: returns a `data_folder_left_out`
     notice per Source folder taken out. The caller passes the Filesystem it used before (`run`: the command
     Filesystem; `fix`, `start`, preview, `unsorted`: `RealFilesystem`).
  3. `void add_learned_rules(Database&)`: enabled Learned rules after the rules file's Rules; throws `DatabaseError`.
     Does nothing for check and fix, so "Learned rules lose every tie" and "check/fix add none" hold by construction.
     `append_learned_rules` is deleted from `learned_rules.{hpp,cpp}` (`learned_rule_name` stays there).
- **The tag** on a Rule is the existing `Rule::learned_id` (empty for the rules file's Rules, the Learned rule's id
  otherwise); the Mover, `why` and `frozen_rule` already read it, so the struct is unchanged.
- **Problem order:** today's, exactly. Config's problems come in the order Config finds them (mostly file order, but
  within one Rule by field, and Source folders before Rules); only check and setup sort by line, because there the
  data-folder destination problems are merged in. Sorting for every purpose would have changed the order of a
  dry run's or Run's stderr lines, so it was not done.
- **Not done, on purpose:** check does not leave out the data folder (`leave_out_own_data_folder` does nothing for
  check). `rules check` has never done so: it lists every Source folder as written and prints no warning, so
  leaving it out would change its output. The "every purpose" checkbox therefore holds for run, fix, preview
  (`unsorted` included) and setup.
- **CLI:** `print_rules_notices(notices, home, out, err)` renders the notices as today (made file on stdout, the
  other two on stderr) and `read_rules(home, purpose, out, err)` (read, print the notices then each problem escaped,
  nothing if unusable) is the thin formatting wrapper. The timer Run calls `Rules::read` itself so it can save
  `problems()` as the last error. Each step is still called at today's point: leave-out after the Session is taken
  (and for the timer after the rules are read), `add_learned_rules` in the same `try` slot as before (between holds
  and the Backlog cutoff), with each command's catch text unchanged. Deleted from `cli.cpp`: `IfMissing`,
  `load_rules`, `leave_out_own_data_folder`, `no_rules_file_text`.
- For ticket 23 (Planner purposes): preview_plan now takes `Rules&` and an `out` stream (for the notice printer);
  the Learned rules must stay read inside the same `try` as the holds and the cutoff, in that order, so a failing read
  leaves the Plan exactly as today. Ticket 25 switches `add_learned_rules` from `Database&` to the Record.
