# 01: Walking skeleton

**What to build:** A buildable, tested, continuously integrated program that does almost nothing yet: running the command-line program prints its help and version, and a test harness can run the program as a separate process against a temporary folder and a temporary database location and assert on the output and exit code. This is the prefactor everything else stands on.

**Blocked by:** None (can start immediately)

**Status:** ready-for-agent

- [ ] Builds from a clean checkout with one documented configure-and-build command; every dependency (command-line parser, TOML parser, test framework, SQLite as bundled source) is fetched at an exact pinned commit or version.
- [ ] Continuous integration on macOS builds and runs all tests with AddressSanitizer and UndefinedBehaviorSanitizer; a deliberately failing test turns it red.
- [ ] The test harness can create a temp Downloads-like folder, run the program as a subprocess, and assert on stdout, exit status, and the resulting folder layout.
- [ ] Running with no arguments prints help; the version command prints a version.
- [ ] `CLAUDE.md` gains a Commands section (build, run all tests, run one test).

## Review notes (deferred)

- The harness has no timeout: a hung child would block the suite. Add one (kill the child, report it) when a ticket first risks a hang (06 or 08).
- Harness failure paths (a failed `pipe`/`fork`, a poll error) can leak descriptors; harden when the harness is next touched.
- `STOWAWAY_SANITIZE` defaults off; CI turns it on.
- "The version command" is satisfied by the `--version` flag; add a `version` subcommand only if wanted.
