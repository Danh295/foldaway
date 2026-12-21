# 40: the "Added Learned rule" line fits a normal terminal

**What to build:** after `fix`, the line "Added Learned rule 1 (.txt -> ~/Documents/Notes): from now on, idle .txt files that no Rule in your rules file matches go there. ..." is about 190 characters, so in a normal-width terminal it wraps in the middle of words ("rule / s file"). Split it into short lines, or shorten it, so it reads well at 80 columns.

**Blocked by:** none

**Status:** done

- [x] Every line `fix` prints when it adds a Learned rule fits in 80 columns for typical paths, without losing what it says (the rule, where files go, that rules-file Rules win, how to list Learned rules).
- [x] Check the other long one-line messages the same way (for example the Receipt-saved line) and list any left as they are.
- [x] Exact-text tests are updated on purpose.

Found by the ticket 18 demo worker (2026-12-06).

## Outcome (2026-12-21)

605/605 tests pass on a clean build with sanitizers. What `fix` prints after it adds a Learned rule is now short
lines (longest 74 columns for `.txt -> ~/Documents/Notes`):

```
Added Learned rule 1 (.txt -> ~/Documents/Notes).
From now on, idle .txt files go there; Rules in your rules file still win.
"foldaway rules learned" lists Learned rules.
Receipt saved: "foldaway log" shows it.
"foldaway undo --run 2" puts it back where foldaway first found it.
```

Decisions:
- "that no Rule in your rules file matches" became "Rules in your rules file still win": the same fact, shorter.
- The line after it when another Learned rule is switched off (shared with `rules learned on`) is split the same way:
  `Turned off Learned rule 1 (...).` then `Only one Learned rule is on for each extension.`
- Both Receipt lines (`fix`'s and a Run's, which was 86 columns) put the undo command on its own line.
- README examples updated. `receipt_test` updated on purpose. The new test
  `FixTest.TheLinesAboutANewLearnedRuleFitAnEightyColumnTerminal` pins the exact text and checks that every line
  is 80 columns or less.

Left as they are (each passes 80 columns only because of a long path or a long message from the system, or is a
question whose answer the user types):
- `Where should it go? Type a folder starting with / or ~/ (nothing cancels): ` (76 columns before the typed folder).
- `Moved <from> -> <to>` and the needs-review line in `fix`, whose length comes from the paths and the detail.
- The missing-rules-file line (`No rules file yet at <path>. Run "foldaway rules check" ...`, about 150 columns
  plus the path), the held-for-review line and the not-a-usable-folder line: longer than 80, but a candidate for
  a later pass rather than this ticket.
- Found by running `rules check`, `run --dry-run`, `run`, `start`, `status`, `log`, `why`, `unsorted`, `undo` and
  `rules learned` in a fresh home with short paths and keeping lines over 80:
  - `start`: the Backlog explanation (221 columns), the "Backlog is left alone for good" answer (about 120) and the
    macOS Downloads permission note (154). These are paragraphs, and the terminal wraps them; splitting them is a
    later pass.
  - `status`: `Timer: cannot tell whether the Homebrew service sh.brew.foldaway is loaded ("brew services list" may
    say).` (106) and the Backlog line (88).
  - A Run or dry run's `  a.pdf: left alone, not idle yet (1 day left, counted from when it was added) (Rule "PDFs")`
    (about 92 plus the name): one line per file, kept on one line so the list stays easy to scan.
  - `rules check` lines, whose length is the rules file's full path.
