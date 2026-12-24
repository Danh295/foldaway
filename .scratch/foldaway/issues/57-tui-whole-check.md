# 57: Check the whole TUI and get it ready to release

**What to build:** One pass over the finished TUI against the spec, the README describing it, and everything prepared for a release the user can choose to make.

**Blocked by:** 56 Mouse, and the keys page

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-tui.md`, sections: all of it, User Stories first. Read GLOSSARY.md and ADRs 0007 and 0008 first. Try it by hand only in a throwaway home folder, never the real one (spec, Further Notes).

- [ ] Each of the 75 user stories is ticked off in the Outcome, with the test or hand check that shows it; gaps are fixed here, or written as new tickets when large
- [ ] An optimised build with no network, as Homebrew does it, works with the FTXUI resource
- [ ] Tried by hand in a throwaway home from first open through run, undo, fix, resolve, editing the rules and a held Lock, in Terminal.app at 80 by 24 and full size
- [ ] An existing 0.1.1 Record, copied into the throwaway home, upgrades and opens with its history
- [ ] The README says bare `foldaway` opens the TUI and what it does; CLAUDE.md's Status, Modules and Milestones match what was built
- [ ] The release notes warn that 0.1.1 cannot open the Record once a newer build has upgraded it
- [ ] Nothing is pushed, tagged or published: the release waits for the user's OK
