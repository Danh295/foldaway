# 18: README and demo

**What to build:** A stranger can understand and install foldaway from the README and watch it work.

**Blocked by:** 17 User validation session

**Status:** ready-for-agent

- [x] The headline is "foldaway tidies your Downloads once you're done with them, shows you what it moved, and puts anything back."
- [x] The README covers install, `start`, the rules file (including `idle_hours`), `log`, `undo`, `fix`, `status`, the permission note and how to stop the service.
- [x] A short demo (a terminal recording) shows a Receipt, an undo and a fix.
- [ ] Every claim in the README is backed by a test or a recorded manual check.

## Outcome so far (2026-12-03): README done, demo left

Written ahead of ticket 17 at the user's request, by a worker on branch `ticket-18-readme`; merged into local main, 419/419 tests pass with sanitizers on a clean build. `/code-review` medium: nits only, fixed or answered. Every example is real output from the binary in a throwaway HOME (trimmed; `idle_hours = 0` where a move had to happen); the worker's claim -> test table is in its report. Left out as unverified: `brew services` on a real install beyond the formula, whether the Downloads grant can be restored or survives an upgrade, and "keeps running after you log in".

User decisions: separate tap repo `Danh295/homebrew-foldaway` (research note 10), install line `brew install danh295/foldaway/foldaway`; the docs (not the code) change so the service log is described as a history of what the timer moved; the formula comment no longer claims the grant survives upgrades; `foldaway --help` opens with the headline (test `Cli.HelpOpensWithTheHeadline`). Ticket 17 may still change wording. Left: the terminal-recording demo, and re-checking claims once the wizard has run.

2026-12-06: demo recorded on branch `ticket-18-demo`. `docs/demo.tape` (charmbracelet vhs) with `docs/demo-setup.sh`, which makes a throwaway HOME under `/private/tmp` with a fake Downloads and `idle_hours = 0`, records `docs/demo.gif` (about 30 seconds, 133 KB): `run`, `log`, `undo`, then `fix` with a Learned rule. Real output from a Release build; shown in the README under the intro. Re-record with `vhs docs/demo.tape`.
