# 42: Bare `foldaway` opens the TUI on real Receipts

**What to build:** Typing `foldaway` in a terminal opens a full-screen TUI inside a plain folder outline with two tabs. Home shows the facts `status` gives, as simple lines; Receipts lists every Run, newest first, with the chosen Receipt in full below. Move with the arrows or `hjkl`, switch with Tab, Shift-Tab or the numbers, refresh with `r`, quit with `q`. It also refreshes by itself every 30 seconds, so a timer Run shows up. This ticket sets the pattern (State, Screens, Shell, and tests that feed keys and read screen text) that every later ticket follows.

**Blocked by:** None (can start immediately)

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-tui.md`, sections: Entry and shape; Work off the screen's thread; Colours (dark set only); Testing Decisions. Read GLOSSARY.md and ADRs 0007 and 0008 first. Try it by hand only in a throwaway home folder, never the real one (spec, Further Notes).

- [ ] Bare `foldaway` opens the TUI only when standard input and standard output are both terminals; otherwise it prints help, and the existing no-arguments test is unchanged. The test hook that treats a pipe as a terminal does not open the TUI
- [ ] FTXUI is pinned at the spec's commit, with the matching Homebrew resource, build flag and release notes; the workflow check that resources match the pins covers it
- [ ] The TUI is its own library beside the core. The boundary tests check that only TUI files include FTXUI, and that the TUI never names the Database or changes a file itself
- [ ] Every look runs in the background, at most one refresh at a time, and the screen stays usable meanwhile
- [ ] A refresh collects status and Receipts at start, on `r` and every 30 seconds; the age of the data is shown. When the Record cannot be read, the last good data stays with a clear warning
- [ ] Selection stays on the same Run after a refresh that adds a newer one
- [ ] A Receipt says as much as `log --full`: moved, put back, left alone and needs review, with groups and files in the CLI's order
- [ ] With no Record yet the TUI says foldaway is not set up and to run `foldaway start` (ticket 54 replaces this), and makes nothing on disk
- [ ] Names from the disk or the user are escaped once, where they are drawn
- [ ] The Stationery dark colours live in one place, by meaning; a word or mark says the same thing as each colour
- [ ] Tabs that later tickets build are left out, not shown empty. The keys that work now are on the bottom line
- [ ] The test pattern is written down briefly where the TUI's tests start
- [ ] Every existing CLI test passes unchanged
