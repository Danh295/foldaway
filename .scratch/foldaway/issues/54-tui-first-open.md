# 54: First-time setup in the TUI

**What to build:** With no Record yet, `foldaway` opens on a welcome screen that says what setup will make, and makes nothing until Enter. Setup then shows what a Run would move, asks the Backlog question, and ends by showing `brew services start foldaway`.

**Blocked by:** 52 Edit rules.toml and see it checked, 53 Ask the Backlog question again

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-tui.md`, sections: First open; The Lock. Read GLOSSARY.md and ADRs 0007 and 0008 first. Try it by hand only in a throwaway home folder, never the real one (spec, Further Notes).

- [ ] Shown only when there is no Record. With a Record but no rules file, Home opens as usual
- [ ] `q` on the welcome screen leaves nothing new on disk
- [ ] The summary is by Rule, with the count left alone by reason, before the Backlog question. The dialog holds the Lock and says the timer waits
- [ ] Esc or `q` at the question saves No, the same as an empty answer in the CLI
- [ ] The last screen says what was chosen and shows the command; foldaway never edits launchd. The normal tabs follow
- [ ] A rules file that cannot be used shows its problems, and `e` opens it before trying again
- [ ] Every ending of setup has its own message saying why it could not finish, a held Lock included
- [ ] Ticket 42's "run `foldaway start`" message is gone
- [ ] Seam tests from an empty temp home through Yes, No, Esc and `q`, checking what is on disk, and with an unusable rules file
