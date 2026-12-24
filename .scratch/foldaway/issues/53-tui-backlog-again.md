# 53: Ask the Backlog question again

**What to build:** `b` asks again whether old files left alone at setup should be tidied, like `run --backlog`. Yes tidies them in this Run, No keeps the choice and runs, and Esc changes nothing. Home shows a quiet line with the cutoff's date while there is one.

**Blocked by:** 45 Home: the Timeline and its widgets, 47 Run now from the TUI

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-tui.md`, sections: The Lock; Actions (Backlog again). Read GLOSSARY.md and ADRs 0007 and 0008 first. Try it by hand only in a throwaway home folder, never the real one (spec, Further Notes).

- [ ] Offered only while a Backlog cutoff is saved; otherwise the key says there is no Backlog being left alone
- [ ] The dialog holds the Lock while it waits, as the CLI does, and says the timer waits meanwhile
- [ ] Esc lets the Lock go with the cutoff kept and no Run made; Recovery's outcome is still shown
- [ ] Quitting, or the TUI ending in any way, while the question is open lets the Lock go
- [ ] Yes and No go on to the Run, with ticket 47's spinner, Receipt and messages
- [ ] Every ending has its own message, and a held Lock is refused with "nothing was changed"
- [ ] Seam tests for Yes, No, Esc, quitting and each ending; one test proves the Lock is free after Esc
