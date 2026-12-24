# 43: Pending, Unsorted, Learned rules and Rules tabs

**What to build:** Four more tabs, all for reading. Pending shows what the next Run would move, and what it would leave alone and why. Unsorted lists the files no Rule matches. Learned rules shows each one and whether it is on. Rules shows each Rule's conditions, destination and idle time, or each problem in the rules file with its line. Each is a list above its detail.

**Blocked by:** 42 Bare `foldaway` opens the TUI on real Receipts

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-tui.md`, sections: Layout (Other tabs); Work off the screen's thread; Prototype details the core does not have. Read GLOSSARY.md and ADRs 0007 and 0008 first. Try it by hand only in a throwaway home folder, never the real one (spec, Further Notes).

- [ ] All four tabs show the same facts, in the same order, as `run --dry-run`, `unsorted`, `rules learned` and `rules check`
- [ ] The refresh shows the quick reads as soon as they are in, and the dry run (with its 3-second wait) when it follows, with a sign that it is still coming
- [ ] The dry run uses Rules read for its own purpose, as the CLI does. A refresh never makes a rules file: with none, the Rules tab says so and the dry run uses the default Rules in memory
- [ ] A rules file with any problem is shown as unusable, with every problem and its line
- [ ] A Source folder that could not be read is named on the tabs it makes incomplete
- [ ] Each tab has an empty state in plain words
- [ ] Selection is kept by identity (path, Learned rule number) across a refresh
- [ ] Nothing the core lacks is shown: no match counts for Learned rules, no Source folder on a single Rule
- [ ] Seam tests for each tab: with data, empty, and with a read failure
