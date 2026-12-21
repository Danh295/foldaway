# 39: list files and Receipt groups in an order people expect

**What to build:** `run` lists files, and the Receipt in `log` groups Rules, in byte order of file names, so capitals come first: `Screenshot...` and `Zoom.pkg` before `lecture-notes.pdf` and `photos.zip`. Finder sorts without regard to letter case, and the groups in `log` follow neither the Rules' order in the rules file nor alphabetical order as a person reads it.

**Decided (user, 2026-12-20):** files sort like Finder: letter case ignored, with a fixed tie-break for names that differ only in case so the order never changes between runs. Receipt groups follow rules-file order, then Learned rules; a group whose Rule has since left the file goes last.

**Blocked by:** none

**Status:** done

- [x] Decide with the user (AskUserQuestion): file order (Finder-like, case-insensitive) and Receipt group order (rules-file order, or alphabetical by Rule name).
- [x] The chosen order is used everywhere a list of files or Rules is shown (`run`, dry run, `log`, `why`, `unsorted`), and the order the Planner processes files in stays deterministic.
- [x] Exact-text tests are updated on purpose, and a test covers mixed-case names.

Found by the ticket 18 demo worker (2026-12-06).

## Outcome

- One order for file names, `name_order_key` in the text kit (`src/text.hpp`): the name folded as a Mac disk compares
  names (`fold_name`: letter case and accent spelling ignored), then the name's own bytes as the tie-break, so names
  that differ only in case (possible only on a case-sensitive disk) always come in the same order. No numeric order
  (`file2` before `file10`): not asked for.
- The Planner sorts each Source folder's entries by it, folding each name once. `run`, the dry run, `why`, `unsorted`
  and the `start` summary list files in Plan order, so all follow it, and the Planner's order stays deterministic.
- Receipt groups in `log` are put in Rule order by `looking::log`, in the report (where the TUI will read it): the
  rules file's Rules as written, then Learned rules by number (all of them, on or off), then Rules in neither, in the
  order their first Move was planned. A missing rules file, or one that cannot be used, counts as holding no Rules;
  `log` reads it without writing anything and never fails because of it. Within a group, files are sorted as the Plan
  lists them (by the Source folder they came from, then by the same name order), so Receipts of Runs planned before
  this change read the same way.
- The `start` summary still groups per Source folder by first appearance (now in the new file order); it is not put
  in Rule order, since the decision named Receipt groups only.
- Tests: the two exact-text tests whose order changed were updated (a planner counter-name test, and the
  left-alone order in the eight-file Receipt test); new tests cover mixed-case names end to end (dry run, `run`,
  `log`), the tie-break (text kit and the Planner with a fake case-sensitive disk) and the group order in `log`.
