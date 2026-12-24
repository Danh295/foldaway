# 41: `fix` finds a bare file name the way `why` does

**What to build:** `fix` reads its argument as a path from the current folder, while `why` also accepts a bare file name. Run from `$HOME`, `foldaway fix todo.txt` prints `There is no file at ~/todo.txt. "foldaway fix" takes one file.`, even though `todo.txt` is in the Source folder (checked by hand, 2026-12-06).

**Decided (user, 2026-12-20):** a bare name is looked up in the current folder first, then the Source folders and the Record (where a moved file is now), through `why`'s lookup. Exactly one match: `fix` goes ahead. Several: it lists each with its full path, asks for the path and changes nothing. It never guesses.

**Blocked by:** none

**Status:** done

- [x] Decide with the user (AskUserQuestion): `fix` looks a bare name up the same way `why` does (current folder first, then Source folders and the Record), and what happens when more than one file matches.
- [x] Uses the same lookup code as `why`, not a copy.
- [x] Tests: a bare name found in a Source folder, one found by the Record after it moved, no match, and more than one match.

Found by the ticket 18 demo worker (2026-12-06).

## Outcome

- `why`'s reading of its argument moved from `looking.cpp` into `FileLookup::typed` (`record.hpp`). `why` and `fix` both
  call it, so the bare-name test (no "/"), the name matching (letter case and accents folded) and
  `Record::file_stories` are one piece of code.
- `fix_look` still takes a file in the current folder first, the same as before. Otherwise it looks up a bare name after
  Recovery, under the Lock. It collects the files in each Source folder with that name and the paths in the
  matching stories where a done Move left the file (`move_that_left_it_here`). It never lists a path that now holds
  some other file. A file reached both ways (one put back by undo) is listed once.
- The Source folders are listed directly through the Filesystem rather than through `why`'s preview Plan. That Plan
  would add the 3-second readiness wait and need the Learned rules merged in. The matching is still `FileLookup`.
- One match: fix goes on as for a typed path. None: "There is no file named X here, in a Source folder or where
  foldaway moved one." Several (new `several_matches`): each full path is listed, Source folders first. Then
  "Nothing was moved. Run "foldaway fix" again with the full path of the one you mean." Exit 1, nothing is recorded.
  "Asks for the path" was taken to mean this message rather than a picker, so fix never chooses for the user.
- Tests in `tests/fix_test.cpp`: a bare name found in a Source folder, one found by the Record after it moved, no
  match, several matches, and the current folder winning over a Source folder.

### Review fixes (2026-12-24)

`/code-review` found three gaps after the merge, each reproduced by a failing test first:

- A moved file renamed on a collision (`a.pdf` now `a (2).pdf`) is found by its old name, as `why` finds it. `fix` now
  takes every file in the matching stories that is still where a done Move left it, whatever its name there. The
  message reads "More than one file is or was named X".
- A Source folder that cannot be read is reported. With at most one match elsewhere, `fix` stops (new `source_unread`)
  and asks for the full path, since the unread folder may hold another. A full path still works.
- A folder or link by that name in the current folder ends the search: "X is not a plain file" (new `not_a_file`, also
  for a typed path). Before, `fix` went on to a file elsewhere.

Several matches are listed in the order people read names (ticket 39's `name_order_key`), Source folders first for the
same name.
