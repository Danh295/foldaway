# 52: Edit rules.toml and see it checked

**What to build:** `e` opens the rules file and the Rules tab shows the new check. With `$EDITOR` set, the terminal is handed over and the check runs on return. With none, the file opens in the Mac's text editor, the TUI stays up, and it checks after each save.

**Blocked by:** 43 Pending, Unsorted, Learned rules and Rules tabs, 47 Run now from the TUI

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-tui.md`, sections: Editing the rules file. Read GLOSSARY.md and ADRs 0007 and 0008 first. Try it by hand only in a throwaway home folder, never the real one (spec, Further Notes).

- [ ] The TUI never writes to an existing rules file. With none, `e` offers to make the default one, as `rules check` does
- [ ] `$EDITOR` holding arguments (`code -w`) works, and the path is passed as an argument, never pasted into a shell command, so an odd path is safe
- [ ] After the editor closes the screen is drawn afresh; an editor that fails to start is said plainly
- [ ] With no `$EDITOR`, it says the file is open in the text editor, looks at the file at that path every couple of seconds, and checks after each save, including editors that save by replacing the file. It never says "checked" before a save
- [ ] `e` acts at once with no question, except when it would make the default file
- [ ] The check's result is a short message, and the dry run refreshes with the new Rules
- [ ] Seam tests cover the save watching (with ticks) and the messages; both editor paths are checked by hand and listed in the Outcome
