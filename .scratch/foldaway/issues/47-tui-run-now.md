# 47: Run now from the TUI

**What to build:** `n` asks once, then runs. A spinner says which step it is on, and the finished Receipt opens. If a Run is already working, the TUI says so and opens that Run's Receipt when it ends. This ticket also makes what the other actions share: the confirm dialog, one action at a time in the background, messages, and the answer to a held Lock.

**Blocked by:** 44 The manila folder look, at every window size

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-tui.md`, sections: The Lock; Work off the screen's thread; Actions (Run now); Keys. Read GLOSSARY.md and ADRs 0007 and 0008 first. Try it by hand only in a throwaway home folder, never the real one (spec, Further Notes).

- [ ] The dialog is centred over the view with its keys on the last line; Enter or `y` confirms, Esc or `n` cancels
- [ ] The spinner's two steps, "Checking that files have finished downloading" and "Moving files", come from a Clock the TUI passes in; the core's Run is unchanged. The title's fold travels down while it works
- [ ] The finished Receipt opens and no macOS banner shows. A Run that moved nothing says so
- [ ] Every ending of the Run report has its own message, and what Recovery settled is shown first
- [ ] The core can say whether the Lock is held now, without making the lock file. The TUI asks only after a refusal, about once a second, until it is free
- [ ] With the Lock held: "a Run is already working", then its Receipt when it ends, or that it ended without moving anything. Nothing is queued
- [ ] At most one action at a time; a refresh that began before the action ended is thrown away, and a new one follows
- [ ] `q` or Ctrl-C while files are changing says foldaway will close when it ends, then closes
- [ ] With no Record yet, `n` does nothing but say foldaway is not set up
- [ ] Seam tests for each ending, the Lock held both ways, and quitting mid-action; the Lock question is tested against a really held Lock
