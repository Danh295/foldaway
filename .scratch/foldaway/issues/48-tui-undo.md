# 48: Undo the chosen Run

**What to build:** `u` on any Run, on Home or in Receipts, asks and then puts its files back. The result lists what went back, and what did not and why.

**Blocked by:** 47 Run now from the TUI

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-tui.md`, sections: Actions (Undo); The Lock. Read GLOSSARY.md and ADRs 0007 and 0008 first. Try it by hand only in a throwaway home folder, never the real one (spec, Further Notes).

- [ ] Offered only when the Receipt says the Run can be undone; otherwise the key says why not
- [ ] The dialog names the Run and says a file that changed, or whose old place is taken, is left where it is
- [ ] The result shows every file put back, left or needing review, and any Learned rules kept
- [ ] Every ending of the undo report has its own message, with Recovery's outcome first
- [ ] With the Lock held it is refused with "nothing was changed"; when that Run ends the TUI refreshes and the user presses `u` again
- [ ] Undo Runs, and Runs undone in full, show in the put-back colour with a word saying so
- [ ] Seam tests for each ending and for the refusal
