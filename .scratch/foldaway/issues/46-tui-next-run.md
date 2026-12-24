# 46: Next Run countdown and files going idle soon

**What to build:** Home's pie clock shows about how long until the timer runs next, and another widget lists the files that become idle soonest. For this the timer's Run saves when it started, and the Plan gives the time a file becomes idle as well as today's words.

**Blocked by:** 45 Home: the Timeline and its widgets

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-tui.md`, sections: What the core gains; Layout (Widgets). Read GLOSSARY.md and ADRs 0007 and 0008 first. Try it by hand only in a throwaway home folder, never the real one (spec, Further Notes).

- [ ] A timer Run saves its start time once its locked Session has opened the Record, also when it then moves nothing; `status`'s report carries it
- [ ] Failing to save it never stops or fails a Run. A timer Run before setup still makes nothing, and one turned away by the Lock saves nothing
- [ ] One new database upgrade step, added at the end, holds both this time and the colour choice ticket 55 will use, so there is only one step. The glossary's Record entry is updated in the same change. An existing Record upgrades with everything in it kept
- [ ] The pie says "about 12 min left", "due now", "every 30 min" (no start saved) or "timer off", counting 30 minutes from the saved start
- [ ] The Plan's decisions gain a typed time at which a waiting file becomes idle; the words are unchanged
- [ ] Going idle soon lists those files, soonest first, in the coming-up colour
- [ ] No CLI text or exit status changes, `status` included
- [ ] Core parts are tested at the command-group seam with a real SQLite Record; the widgets at the TUI seam with a fixed Clock
