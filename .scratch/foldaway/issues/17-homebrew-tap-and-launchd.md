# 17: Homebrew tap and background service

**What to build:** A Mac user installs Foldaway with `brew install` from the developer's own tap and starts the watcher in the background with `brew services start`, without building anything.

**Blocked by:** 15 Real FSEvents adapter

**Status:** ready-for-agent

- [ ] A tap repository holds a formula that builds a tagged release of Foldaway from source (CMake, pinned dependencies) and installs the `foldaway` command.
- [ ] The formula's service block runs `foldaway watch`; `brew services start foldaway` and `stop` work, and the lock refuses a second file-changing command while it runs.
- [ ] `brew audit` and `brew test` pass on a clean machine or CI runner.
- [ ] Install, start, sort a file, stop and uninstall were done by hand once on a Mac that is not the development machine, and the result is recorded in this ticket.
- [ ] The README explains how to install, how to see what the background service did (`foldaway why`, the log location), and how to stop it.
- [ ] A permission-denied macOS folder is reported with where to fix it in System Settings, including when run as a service.
