# 01: Walking skeleton

**What to build:** A buildable, tested, continuously integrated program that does almost nothing yet: running the command-line program prints its help and version, and a test harness can run the program as a separate process against a temporary folder and a temporary database location and assert on the output and exit code. This is the prefactor everything else stands on.

**Blocked by:** None (can start immediately)

**Status:** done

- [x] Builds from a clean checkout with one documented configure-and-build command; every dependency (command-line parser, TOML parser, test framework, SQLite as bundled source) is fetched at an exact pinned commit or version.
- [x] Continuous integration on macOS builds and runs all tests with AddressSanitizer and UndefinedBehaviorSanitizer; a deliberately failing test turns it red.
- [x] The test harness can create a temp Downloads-like folder, run the program as a subprocess, and assert on stdout, exit status, and the resulting folder layout.
- [x] Running with no arguments prints help; the version command prints a version.
- [x] `CLAUDE.md` gains a Commands section (build, run all tests, run one test).

## Review notes

Fixed after the Codex review (see `docs/reviews/ticket-01-codex-review.md`): UBSan now aborts instead of continuing, an
outer CTest timeout, GoogleMock no longer built, dependencies private to the core library, SQLite extraction timestamp
option removed, the checkout action pinned to a commit.

Deferred to a dedicated harness-hardening task, to be done before tickets 06 and 08 depend on the harness:
- Scoped ownership for pipe descriptors and the child process (leaks on a failed `pipe` or `fork`); check `read`, `poll`,
  `waitpid`, and `dup2` results instead of treating errors as end of input or success.
- A deadline that kills and reaps a hung child with its captured output.
- Clean up the temporary folder if the `Sandbox` constructor throws part-way.
- Isolation of the program's home folder is tracked in tickets 02 and 05.
- The "version command" is satisfied by the `--version` flag.

## Outcome (recorded 2026-12-06)

Built in commit 7d014e6 (walking skeleton) with review fixes in d639132 and 6184b18; the Status line was never updated at the time. Every criterion holds in main: pinned dependencies in `cmake/Dependencies.cmake`, sanitizer CI in `.github/workflows/ci.yml`, the subprocess harness in `tests/harness.hpp`, `Cli.NoArguments*` and the version command tested in `tests/cli_test.cpp`, and the Commands section in `CLAUDE.md`.
