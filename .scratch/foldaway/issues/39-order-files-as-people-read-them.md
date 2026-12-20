# 39: list files and Receipt groups in an order people expect

**What to build:** `run` lists files, and the Receipt in `log` groups Rules, in byte order of file names, so capitals come first: `Screenshot...` and `Zoom.pkg` before `lecture-notes.pdf` and `photos.zip`. Finder sorts without regard to letter case, and the groups in `log` follow neither the Rules' order in the rules file nor alphabetical order as a person reads it.

**Decided (user, 2026-12-20):** files sort like Finder: letter case ignored, with a fixed tie-break for names that differ only in case so the order never changes between runs. Receipt groups follow rules-file order, then Learned rules; a group whose Rule has since left the file goes last.

**Blocked by:** none

**Status:** ready-for-agent

- [x] Decide with the user (AskUserQuestion): file order (Finder-like, case-insensitive) and Receipt group order (rules-file order, or alphabetical by Rule name).
- [ ] The chosen order is used everywhere a list of files or Rules is shown (`run`, dry run, `log`, `why`, `unsorted`), and the order the Planner processes files in stays deterministic.
- [ ] Exact-text tests are updated on purpose, and a test covers mixed-case names.

Found by the ticket 18 demo worker (2026-12-06).
