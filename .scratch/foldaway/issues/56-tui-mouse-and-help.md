# 56: Mouse, and the keys page

**What to build:** Everything can be clicked: tabs, rows, files, buttons and dialog keys, and the wheel scrolls. `?` shows every key and what each colour means.

**Blocked by:** 48 Undo the chosen Run, 50 Fix a file by picking a folder, 51 Resolve a review, and switch a Learned rule, 54 First-time setup in the TUI, 55 Light colours behind `c`

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-tui.md`, sections: Keys; Layout (Bottom edge). Read GLOSSARY.md and ADRs 0007 and 0008 first. Try it by hand only in a throwaway home folder, never the real one (spec, Further Notes).

- [ ] Clicking a tab, row, file, folder or button does what its key does; the wheel scrolls the pane under the pointer
- [ ] While a dialog is open, clicks behind it do nothing
- [ ] Clicks land correctly at each window size, with the header hidden, and after scrolling
- [ ] The bottom line shows only keys that work on the current selection, in every view and dialog, and fits at 80 columns
- [ ] `?` lists every key in the spec's table and the colours' meanings, and fits or scrolls at 80 by 24
- [ ] Every key with nothing to act on says what to choose first
- [ ] Seam tests feed clicks at positions read from the rendered text
