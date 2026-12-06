# 19: Hooks module and text kit (prefactor)

**What to build:** All test hooks are read in one module at start-up and handed to the module that needs them, and the CLI's small text helpers exist once. Nothing a user sees changes.

**Blocked by:** None (can start immediately)

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Hooks module; CLI adapter (text kit); Absorbed cleanups. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [ ] One module reads every `FOLDAWAY_TEST_*` value (readiness wait, assume a terminal, banner to a file, the `launchctl` stand-in, the fault Filesystem's settings) once and passes each value in; no other module calls getenv for hooks or carries a hooks `#ifdef`
- [ ] An optimised build still contains no hooks (the existing check that a Release build has none still holds)
- [ ] One pluralising helper and one lowercasing helper replace the copies; name folding moves out of the Planner's header to the text helpers
- [ ] The choice of Filesystem (real or test-steerable) is made through the hooks module, ready for the Session to use
- [ ] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [ ] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)
