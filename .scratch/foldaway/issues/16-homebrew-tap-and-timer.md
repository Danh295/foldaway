# 16: Homebrew tap and 30-minute timer

**What to build:** A Mac user installs foldaway with `brew install` from the developer's tap and starts it with `brew services start foldaway`; a 30-minute timer runs `foldaway run --scheduled`. This is v0.1.

**Blocked by:** 12 `status`, 13 `start` and Backlog

**Status:** ready-for-agent

- [ ] A tap repository holds a formula that builds a tagged release from source with pinned dependencies and installs `foldaway`.
- [ ] The service block runs `foldaway run --scheduled` every 30 minutes through the `opt/` path, so an upgrade keeps the same path; `brew services start` and `stop` work.
- [ ] `brew audit` and `brew test` pass on a clean machine or CI runner.
- [ ] Done by hand once on a Mac that is not the development machine and recorded here: install, start, a file sorted by the timer, stop, uninstall, plus the permission checks: whether a first run from a terminal restores a missing grant, what System Settings shows for the binary, and whether a real Homebrew upgrade keeps the grant.
- [ ] `status` shows a denied permission under the real service and the message works.
- [ ] From the ticket 09 review (user decided): the denied-permission hand check with a reset grant (`tccutil reset SystemPolicyDownloadsFolder`, done by the user, not by an agent) is done here on the real `brew services` install, and `status` shows the error.
- [ ] From the ticket 08 review (user decided): `run --scheduled` with no rules file creates nothing on disk (today it creates the data folder and lock file before giving up).
