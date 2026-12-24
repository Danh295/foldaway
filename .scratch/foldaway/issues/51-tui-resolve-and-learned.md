# 51: Resolve a review, and switch a Learned rule

**What to build:** `x` marks a needs-review Move resolved after asking, so Runs stop holding that file back. `t` switches a Learned rule on or off at once.

**Blocked by:** 43 Pending, Unsorted, Learned rules and Rules tabs, 47 Run now from the TUI

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-tui.md`, sections: Actions (Resolve, Learned rule on/off); Keys. Read GLOSSARY.md and ADRs 0007 and 0008 first. Try it by hand only in a throwaway home folder, never the real one (spec, Further Notes).

- [ ] `x`'s dialog names both places to look first
- [ ] A resolved review leaves Needs you, where Home has it, and the `!` goes when nothing else needs the user
- [ ] `t` acts with no question, and names any other rule for that extension that was switched off
- [ ] Both work while the Lock is held, since neither takes it
- [ ] Every outcome in the two reports has its own message, and a Record that cannot be read is said plainly
- [ ] Selection stays on the same item after the refresh that follows
- [ ] Seam tests for each outcome
