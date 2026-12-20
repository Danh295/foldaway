# 41: `fix` finds a bare file name the way `why` does

**What to build:** `fix` reads its argument as a path from the current folder, while `why` also accepts a bare file name. Run from `$HOME`, `foldaway fix todo.txt` prints `There is no file at ~/todo.txt. "foldaway fix" takes one file.`, even though `todo.txt` is in the Source folder (checked by hand, 2026-12-06).

**Decided (user, 2026-12-20):** a bare name is looked up in the current folder first, then the Source folders and the Record (where a moved file is now), through `why`'s lookup. Exactly one match: `fix` goes ahead. Several: it lists each with its full path, asks for the path and changes nothing. It never guesses.

**Blocked by:** none

**Status:** ready-for-agent

- [x] Decide with the user (AskUserQuestion): `fix` looks a bare name up the same way `why` does (current folder first, then Source folders and the Record), and what happens when more than one file matches.
- [ ] Uses the same lookup code as `why`, not a copy.
- [ ] Tests: a bare name found in a Source folder, one found by the Record after it moved, no match, and more than one match.

Found by the ticket 18 demo worker (2026-12-06).
