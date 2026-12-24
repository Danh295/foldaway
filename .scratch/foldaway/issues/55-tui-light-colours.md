# 55: Light colours behind `c`

**What to build:** `c` switches between the dark Stationery colours and a second set of darker inks for light backgrounds. The choice is remembered.

**Blocked by:** 46 Next Run countdown and files going idle soon

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-tui.md`, sections: Colours; What the core gains (the colour set chosen). Read GLOSSARY.md and ADRs 0007 and 0008 first. Try it by hand only in a throwaway home folder, never the real one (spec, Further Notes).

- [ ] The light set gives each meaning in the spec's table a darker ink, with at least 4.5:1 contrast on white for every text colour, the title included; a test works the contrast out
- [ ] The choice is saved in the Record through the Record edits, without the Lock, in the place ticket 46's upgrade step made, and used at the next open. Before there is a Record it switches but is not saved
- [ ] Failing to save it is a short message; the colours still switch
- [ ] With `NO_COLOR` set, every meaning still has its word, mark or position, and the selected row can still be seen
- [ ] Every view reads its colours from the one place, so none keeps a dark colour on the light set
- [ ] Checked by eye on a light and a dark theme, in Terminal.app and in a terminal with 24-bit colour
