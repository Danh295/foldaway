# 14: `fix` and Learned rules

**What to build:** `foldaway fix <file>` repairs one wrong move and can add a Learned rule, and Learned rules can be listed and switched off.

**Blocked by:** 08 Undo, 11 Recovery for undo and review

**Status:** ready-for-agent

- [ ] `fix` moves one file where the user says, as its own Run with a Receipt; it works on a file foldaway moved and on one still in a Source folder, and refuses (recording nothing) a file someone else moved.
- [ ] A `fix` Move records two paths: where the file was before the fix (for recovery) and where undo should put it (where foldaway first found it).
- [ ] "From now on" is asked only for an extension no hand-written Rule covers; otherwise it says "Your rules.toml sends .pdf to PDFs. Edit it to change that." A file with no extension is moved with no question.
- [ ] Learned rules live in the database, never the rules file, lose ties to hand-written rules, use the top-level idle time, and can be turned off.
- [ ] `rules learned` lists them with numeric ids; `rules learned off <id>` and `on <id>` switch one.
- [ ] A Learned rule stays after `undo` of its `fix` Run, and undo prints one line naming it and the exact `rules learned off <id>` command.
- [ ] Without a terminal `fix` prints a clean error. Tests cover own move, still in a Source folder, moved by someone else, no extension, a covered extension, and undo of a fix.
- [ ] From ticket 08: undo puts a file back at its Move's `original_path`. A `fix` Move needs a separate put-back path (story 43): record where the file actually was before the fix (for recovery) and where undo should put it (where foldaway first found it), and make undo of a `fix` Run use the latter.
