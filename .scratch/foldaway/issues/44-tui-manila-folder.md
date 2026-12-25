# 44: The manila folder look, at every window size

**What to build:** The TUI looks like the folder in the spec's mockup: a big first tab with the name in Double line letters, which is also Home, five small slanted tabs, and the contents inside one outline. It steps down as the window narrows, hides its header on `H` or a click on the button, and says "make the window larger" below 80 by 24.

**Blocked by:** 42 Bare `foldaway` opens the TUI on real Receipts

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-tui.md`, sections: Layout (mockup, Title, Bottom edge); Window sizes; Colours. Read GLOSSARY.md and ADRs 0007 and 0008 first. Try it by hand only in a throwaway home folder, never the real one (spec, Further Notes).

- [ ] The title letters, the fold and its two colours match the spec, live in one place, and dim on the other tabs
- [ ] The steps in the spec's window-size table hold; under 30 rows the one-line tab is used at any width
- [ ] Below 80 columns or 24 rows only the message shows, and `q` still quits; making the window larger brings the view back as it was
- [ ] `H` and the button hide and show the header; hidden, the timer's state moves to the top right
- [ ] Short tab names are used where the table says, for all six tabs, whichever of them exist when this lands
- [ ] The focused pane has a heavy manila border; no gradients; lines too long are cut at the end and never overwrite others, except inside a Receipt, where they keep wrapping onto the next row (decided 2026-12-24: a narrow window must never hide where a file went)
- [ ] Bottom edge: the data's age or warning on the left, short messages on the right for about 8 seconds
- [ ] Seam tests render at 80, 100, 116, 117 and 140 columns, at 29 and 30 rows, and too small
- [ ] Checked by eye in Terminal.app (256 colours)
