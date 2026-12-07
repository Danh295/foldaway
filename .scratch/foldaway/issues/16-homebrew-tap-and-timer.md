# 16: Homebrew tap and 30-minute timer

**What to build:** A Mac user installs foldaway with `brew install` from the developer's tap and starts it with `brew services start foldaway`; a 30-minute timer runs `foldaway run --scheduled`. This is v0.1.

**Blocked by:** 12 `status`, 13 `start` and Backlog

**Status:** ready-for-human

- [x] A tap repository holds a formula that builds a tagged release from source with pinned dependencies and installs `foldaway`.
- [ ] The service block runs `foldaway run --scheduled` every 30 minutes through the `opt/` path, so an upgrade keeps the same path; `brew services start` and `stop` work.
- [x] `brew audit` and `brew test` pass on a clean machine or CI runner.
- [ ] Done by hand once on a Mac that is not the development machine and recorded here: install, start, a file sorted by the timer, stop, uninstall, plus the permission checks: whether a first run from a terminal restores a missing grant, what System Settings shows for the binary, and whether a real Homebrew upgrade keeps the grant.
- [ ] `status` shows a denied permission under the real service and the message works.
- [ ] From the ticket 09 review (user decided): the denied-permission hand check with a reset grant (`tccutil reset SystemPolicyDownloadsFolder`, done by the user, not by an agent) is done here on the real `brew services` install, and `status` shows the error.
- [x] From the ticket 08 review (user decided): `run --scheduled` with no rules file creates nothing on disk (today it creates the data folder and lock file before giving up).

## Outcome so far (2026-12-06): agent part done, tap install checked, most hand checks left

Built by a worker on branch `ticket-16` (10 commits), merged into local main; 417/417 tests pass with sanitizers on a clean build. `/code-review` medium ran on the first build and again on the follow-up: three important wizard bugs fixed (check Rule added twice, a missing rules file stopping stage 7, a failed command stopping the wizard before its report); nits fixed except one (the formula's placeholder sha256 can't be checked by CI on the tag itself; RELEASING.md and the wizard catch it).

What is in main:
- `packaging/homebrew/foldaway.rb`: builds the tagged tarball offline from `resource` blocks (CLI11, toml++, SQLite amalgamation, same pins as `Dependencies.cmake`) passed in through `FETCHCONTENT_SOURCE_DIR_<NAME>`; a pin without a resource fails the build instead of reaching the network. `test do` block; `service do` runs `opt_bin/"foldaway" run --scheduled`, `run_type :interval`, `interval 1800`, log at `var/log/foldaway.log`. GoogleTest is now fetched only where tests are built.
- `.github/workflows/homebrew.yml` (push to main only): checks the pins agree, installs from source in a throwaway tap, runs `brew test` and `brew audit --strict`, checks the service plist. **Never run yet.**
- `packaging/homebrew/RELEASING.md` (release steps) and `packaging/homebrew/manual-check-wizard.sh` (12 stages for the user's steps; writes `~/foldaway-hand-check.md` to paste here).
- `status` with a denied permission under a loaded service: tested through a new test-build hook, `FOLDAWAY_TEST_DENY_FOLDER` (the folder answers EPERM); the real grant change is the wizard's stage 8.
- No rules file: user decision (it contradicted ticket 12's decision): split the cases. A timer run with no rules file **and** no data folder (start never ran) makes nothing on disk and exits 0; once the data folder exists, a missing or broken rules file is saved as the last error, as ticket 12 decided. Plain `run` unchanged. `status` works out a missing rules file from the disk each time and says it once.

Orchestrator check: a Release build has 0 `FOLDAWAY_TEST` strings and fetches no GoogleTest; a plain (unsanitized, unoptimised) configure still fetches GoogleTest and builds the tests.

Other user decisions: keep the service log for v0.1; no minimum macOS version until something fails.

Left for the user: push main so the Homebrew CI job runs (fix anything `brew audit --strict` reports); make `Danh295/foldaway` public (Homebrew can't download a private repo's tarball); tag v0.1.0 and create the tap repo per RELEASING.md; run the wizard on a second Mac (install, `brew services start`/`stop`, a file sorted by the timer, `tccutil reset SystemPolicyDownloadsFolder` and `status`, System Settings, upgrade keeps the grant, uninstall) and paste the results here.

First CI run after the push (2026-12-03): `ci` green; the Homebrew job installed from source offline and passed `brew test` and `brew audit --strict`, but its plist check failed: Homebrew 6.0.22 renamed the launchd label and plist from `homebrew.mxcl.<name>` to `sh.brew.<name>`, which also meant `foldaway status` was asking launchd about the wrong label. User decision: pin `sh.brew.foldaway` in the formula (`name macos:`, honoured since Homebrew 4.0.19); `kServiceLabel`, the wizard and RELEASING.md use it; CI now builds the plist `brew services` would load, checks Label, interval and arguments, and compares it byte for byte with the file install wrote. 418/418 tests pass on a clean build. No one has the old label yet (v0.1 not released), so no upgrade note is needed.

Homebrew CI job green on run 47257479038 (install from source offline, `brew test`, `brew audit --strict`, service plist checks); `ci` green on run 47257479013.

### Hand check on the development Mac (2026-12-06), partial

There is no second Mac (only a Windows PC), so the user ran the wizard on the development Mac (macOS 26.7.3, arm64, Homebrew 7.0.19). Nothing of foldaway was installed before it (no rules file, data folder, launch agent or binary on PATH), but the terminal already had Downloads access, so permission results here count for less than they would on a clean Mac. Raw output is in `~/foldaway-hand-check/` on that Mac. Some of the wizard's answers were typed into the wrong questions; the results below come from the saved command output, launchd and the database, not from those answers.

Done:
- Install from the published tap (`brew install danh295/foldaway/foldaway`, v0.1.0 tarball): exit 0, `foldaway --version` gives 0.1.0. `brew test` and `brew audit --strict`: exit 0. This ticks the tap criterion.
- `brew services start foldaway`: exit 0, label `sh.brew.foldaway`, listed as `scheduled` with `~/Library/LaunchAgents/sh.brew.foldaway.plist`.
- Under the service: Run 1 at 13:01 moved 37 idle files from the real Downloads into the PDFs, Images and other folders (the Backlog was not declined: no cutoff is saved). launchd shows 4 runs, last exit 0; later runs logged "Nothing moved". So the launchd job could read and move files in Downloads on this Mac. `status` under the service: timer loaded, last error none.

Not done, so these criteria stay open:
- The wizard's own timer file (`foldaway-timer-check.txt`, stage 7) was never sorted. The stage did not finish, and the check Rule was taken out again, so the file is still in Downloads.
- No Downloads prompt or System Settings entry was recorded.
- No `tccutil reset`, so no denied-permission `status` under the real service. "A first terminal run restores the grant" was answered yes, but nothing had been reset, so this proves nothing.
- `brew services stop` and `brew uninstall`: not run. The service is still installed and running on the development Mac.

Upgrade check (2026-12-07, development Mac, run by Claude at the user's request): `brew upgrade danh295/foldaway/foldaway` went from 0.1.0 to 0.1.1 (the v0.1.1 release). With no `brew services restart`, `launchctl kickstart -k gui/$UID/sh.brew.foldaway` ran the job at once. launchd's program is `/opt/homebrew/opt/foldaway/bin/foldaway`, so it now runs the 0.1.1 binary from a new Cellar folder. The Run exited 0, the log (written 00:36) lists the 15 items in Downloads ("Nothing moved; 15 items left alone"), and `status` says last error none. No prompt appeared. On this Mac the upgrade kept Downloads access, so the README needs no after-upgrade note. The same caveat applies as above: the terminal here already had Downloads access, so a clean Mac could still behave differently.
