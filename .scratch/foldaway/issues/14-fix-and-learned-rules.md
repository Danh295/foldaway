# 14: `fix` and Learned rules

**What to build:** `foldaway fix <file>` repairs one wrong move and can add a Learned rule, and Learned rules can be listed and switched off.

**Blocked by:** 08 Undo, 11 Recovery for undo and review

**Status:** done

- [x] `fix` moves one file where the user says, as its own Run with a Receipt; it works on a file foldaway moved and on one still in a Source folder, and refuses (recording nothing) a file someone else moved.
  - Note: `src/fix_command.*`, and `Mover::fix` in `src/mover_fix.cpp`. It uses the same intent-record protocol and "name (2)" naming as a sort Run, the Run kind is fix, and `recover_first` runs first.
    - "Foldaway moved it" means a done Move of a sort or fix Run with the file's disk and inode, whose destination still holds that file (by any spelling). Size and modified time are not compared, so a file the user edited still counts.
    - "In a Source folder" means directly inside one, compared by folder identity.
    - Anything else is refused with nothing recorded. No data folder is made when there is no database yet. A file a needs-review Move holds is refused too.
    - The Lock is let go while the user answers. Afterwards recovery runs again and the file, its place and the folder are checked again. If any of them changed, nothing is moved.
    - The folder must be absolute or start with `~/`, have no `..`, and pass `Planner::destination_problem`. That refuses the data folder, a Source folder, the folder the file is already in, and a different disk.
    - An empty answer or the end of input prints "Nothing was moved." and exits 1.
    - Receipts list fix Moves under `Rule "fix"`.
- [x] A `fix` Move records two paths: where the file was before the fix (for recovery) and where undo should put it (where foldaway first found it).
  - Note: migration 6 adds `moves.put_back_path`. It is NULL except on fix Moves of files foldaway had moved, and fixing a fix carries the first put-back path forward. `original_path` stays the path from before the fix, which recovery and review holds use.
- [x] "From now on" is asked only for an extension no hand-written Rule covers; otherwise it says "Your rules.toml sends .pdf to PDFs. Edit it to change that." A file with no extension is moved with no question.
  - Note: a hand-written Rule covers an extension if its only condition is an extensions list that holds it, or if it has no conditions at all. A Rule that also needs a name glob or a size does not cover it. The message names the Rule. When an enabled Learned rule already sends that extension to the chosen folder, fix says so and does not ask.
- [x] Learned rules live in the database, never the rules file, lose ties to hand-written rules, use the top-level idle time, and can be turned off.
  - Note: they are in the `learned_rules` table (migration 6; ticket 12 added none).
    - `run`, the dry run and `unsorted` add the enabled ones after the hand-written Rules, named "Learned rule N (.ext)", with no idle time of their own.
    - At most one is on per extension. Adding one, or turning one on, switches the others for that extension off and says so (the user kept this).
- [x] `rules learned` lists them with numeric ids; `rules learned off <id>` and `on <id>` switch one.
  - Note: `src/learned_rules.*`. It never makes a database and takes no Lock, because it changes only the record. An unknown id prints "There is no Learned rule N." and exits 1.
- [x] A Learned rule stays after `undo` of its `fix` Run, and undo prints one line naming it and the exact `rules learned off <id>` command.
  - Note: `print_learned_rules_kept`, called from `undo_command`, prints one line for each enabled Learned rule the undone Run added. The line contains "foldaway rules learned off N".
- [x] Without a terminal `fix` prints a clean error. Tests cover own move, still in a Source folder, moved by someone else, no extension, a covered extension, and undo of a fix.
  - Note: `input_is_terminal` checks whether stdin is a terminal. Only a build with test hooks reads `FOLDAWAY_TEST_ASSUME_TERMINAL=1`.
    - The harness now gives every run /dev/null as stdin, and `Sandbox::run_with_answers` pipes answers in.
    - `tests/fix_test.cpp` (19 tests) covers every case listed. It also covers fixing a fix, a fix Run stopped before and after its rename, a Learned rule's idle time, a Learned rule losing a tie, turning one off and on, and refusals.
- [x] From ticket 08: undo puts a file back at its Move's `original_path`. A `fix` Move needs a separate put-back path (story 43): record where the file actually was before the fix (for recovery) and where undo should put it (where foldaway first found it), and make undo of a `fix` Run use the latter.
  - Note: `undoable_moves` reads `coalesce(put_back_path, original_path)` into `DoneMove::put_back`, and `Mover::undo` uses it as the reverse Move's destination. Three tests cover it: undo of a fix, undo of a fixed fix, and undo of a fix Run stopped after its rename. Reverting that one line makes all three fail.
  - Note (user decision after review): a fix Move of a file foldaway had moved names the Move it replaced (`fixes_move_id`, migration 6). When undo (or recovery of a stopped undo) puts the fix's file back, `mark_reversed` marks that Move, and any Move it replaced in turn, undone in the same write, with `put_back_by_run`. Its Receipt then says "put back by Run N", and bare `undo` moves on to older Runs. A fix of a file still in a Source folder replaces no Move.

## Outcome (2026-12-02)

Merged into local main with ticket 12, 351/351 tests pass with sanitizers on a clean build. /code-review medium ran (Codex retired). Fix and Learned rules are schema migration 6. User decisions: one Learned rule on per extension; a fix into a Source folder is refused; the covered-extension message names the Rule; fix Moves show under Rule "fix"; cancelling exits 1; the Lock is released while the user answers, then everything is re-checked; a Rule with a name or size condition does not count as covering an extension; each fix Move records the Move it replaced (`fixes_move_id`), and undoing the fix marks that Move undone ("put back by Run N"), so bare `undo` reaches older Runs. Left as nits: `undo --run N` on an older sort Run still tries a Move a later fix replaced (reported like a file moved by hand); a hand-written Rule named like "Learned rule 1 (.pdf)" could make Receipts ambiguous.
