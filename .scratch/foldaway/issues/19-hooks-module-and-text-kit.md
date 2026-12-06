# 19: Hooks module and text kit (prefactor)

**What to build:** All test hooks are read in one module at start-up and handed to the module that needs them, and the CLI's small text helpers exist once. Nothing a user sees changes.

**Blocked by:** None (can start immediately)

**Status:** done

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Hooks module; CLI adapter (text kit); Absorbed cleanups. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [x] One module reads every `FOLDAWAY_TEST_*` value (readiness wait, assume a terminal, banner to a file, the `launchctl` stand-in, the fault Filesystem's settings) once and passes each value in; no other module calls getenv for hooks or carries a hooks `#ifdef`
- [x] An optimised build still contains no hooks (the existing check that a Release build has none still holds)
- [x] One pluralising helper and one lowercasing helper replace the copies; name folding moves out of the Planner's header to the text helpers
- [x] The choice of Filesystem (real or test-steerable) is made through the hooks module, ready for the Session to use
- [x] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [x] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

## Outcome (2026-12-06)

427/427 tests pass with sanitizers (ctest, and the test binary run as one process). A Release build has no
`FOLDAWAY_TEST` strings and no FaultFilesystem symbols. No behaviour change; no existing test file edited.

- **Hooks module** (`src/hooks.{hpp,cpp}`): `struct Hooks { optional<seconds> settle_wait; bool assume_terminal;
  optional<path> notify_file; optional<string> launchctl; FaultSettings fault; }`, `Hooks read_hooks()` and
  `std::unique_ptr<Filesystem> command_filesystem(const Hooks&)`. `hooks.cpp` is the only file in `src/` with a hooks
  `#ifdef` or a getenv for hooks (HOME in `paths.cpp` is not a hook). Without hooks, `read_hooks()` is empty and
  `command_filesystem` gives a `RealFilesystem`; with them, always a `FaultFilesystem` (as before). The Session should
  take a `const Hooks&` (or the Filesystem made from it) instead of calling `command_filesystem` itself. Only `run`,
  `undo` and `fix` use the command Filesystem; the dry run, `start`, `why` and the fix's data-folder check still use a
  plain `RealFilesystem`, as before (so `FOLDAWAY_TEST_DENY_FOLDER` reaches only `run`, `undo` and `fix`).
- `run_cli` reads the hooks once, beside `home`, and hands values down: `settle_wait(hooks)` and `has_terminal(hooks)`
  (`assume_terminal || input_is_terminal()`) are small helpers in `cli.cpp`; `input_is_terminal()` is now only isatty.
- **Fault Filesystem** (`src/fault_filesystem.{hpp,cpp}`): `struct FaultSettings` (stop before/after, alter before a
  rename attempt, denied folder) and `class FaultFilesystem(FaultSettings)`, now public, no getenv and no `#ifdef`.
  `fault_filesystem.cpp` is compiled only when hooks are on (a `target_sources` generator expression in
  `CMakeLists.txt`, the same condition as the `FOLDAWAY_TEST_HOOKS` define). Boundaries' allow-list name still fits.
- **Changed signatures:** `undo_command(home, run, Filesystem&, out, err)`; `fix_command(home, rules, file,
  Filesystem&, in, out, err)`; `status_command(home, const std::string& launchctl, out, err)`;
  `service_state(const std::string& launchctl)` with `kLaunchctlProgram` ("/bin/launchctl") in `service_check.hpp`;
  `notify_moved(moved, receipt_saved, const std::optional<std::filesystem::path>& words_file)`.
- **Text kit** (`src/text.{hpp,cpp}`): `template <std::integral N> count(n, one, many)` ("1 file", "2 files");
  `lowercase(std::string)` (A-Z only); `fold_name` moved out of `planner.hpp` (callers include `text.hpp`). The copies in
  cli, status, start, receipt, undo, notify, idle, config, rule_engine, fix and prompt are gone. Kept on purpose: the
  Planner's `ends_with_ignoring_case`/`starts_with_ignoring_case` (comparisons, not lowercasing copies) and number-free
  word choices ("to see it." / "them.", "its one remaining file has").
- Not done here: the spec's fourth text-kit item (choosing `display_path` vs `tilde_path`) is not on this ticket's
  list, and no reshape ticket names it; it belongs with the CLI adapter's rendering (tickets 30-36).
- `tests/harness.hpp`'s top comment still points at `src/fault_filesystem.hpp` for the fault Filesystem (still true for
  the class; the variables are now listed in `hooks.hpp`). Left alone: existing test files are not edited.
