# 45: Home: the Timeline and its widgets

**What to build:** The TUI opens on Home. Every Run is on a Timeline, newest first, with the latest opened up as a full Receipt. Beside it are rounded widgets: Today, Needs you, Moved per day, and one per Source folder. Enter on something that needs you takes you to it, and the Home tab carries `!` while anything does. Ticket 46 adds the Next Run and Going idle soon widgets.

**Blocked by:** 43 Pending, Unsorted, Learned rules and Rules tabs, 44 The manila folder look, at every window size

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-tui.md`, sections: Layout (Timeline, Widgets); Window sizes; Prototype details the core does not have. Read GLOSSARY.md and ADRs 0007 and 0008 first. Try it by hand only in a throwaway home folder, never the real one (spec, Further Notes).

- [ ] Timeline marks, spacing and one-line summaries follow the spec; it never says who started a Run
- [ ] Needs you lists unresolved reviews, rules file problems (a missing rules file too), the last error and unread Source folders, then the Unsorted count and how many files the next Run moves. Only the first four kinds put `!` on the Home tab, seen from every tab
- [ ] Enter on each Needs you line opens the right tab with the right item chosen
- [ ] Today and Moved per day (14 days) count files moved by Runs and fixes, not undos, by the local date each Run started, using the Receipts alone
- [ ] A Source folder widget shows how many items its dry run lists, in rules-file order
- [ ] From 80 to 115 columns Needs you sits above the Timeline and the other widgets are left out; from 116 all widgets show, and scroll when they do not fit
- [ ] Files and Runs chosen on Home count as the chosen file or Run for every action key
- [ ] Seam tests: full, empty, with failures, a day boundary with a fixed Clock and time zone, and both arrangements
