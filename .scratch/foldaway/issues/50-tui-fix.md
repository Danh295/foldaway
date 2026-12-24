# 50: Fix a file by picking a folder

**What to build:** `f` on a file opens a folder browser with the Rules' destination folders on top. Pick a folder, confirm from and to, optionally add a Learned rule, and the file moves. `f` also works from a `why` answer, so a typed file can be fixed.

**Blocked by:** 49 Why, for a chosen or typed file

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-tui.md`, sections: Actions (Fix, Type a file); The Lock; What the core gains (subfolders). Read GLOSSARY.md and ADRs 0007 and 0008 first. Try it by hand only in a throwaway home folder, never the real one (spec, Further Notes).

- [ ] Uses the core's three calls (look, check the folder, do it); the Lock is not held while browsing
- [ ] The browser opens in the file's current folder with the existing destination folders pinned on top. It picks existing folders only, never makes one, leaves out hidden folders, and says when a folder cannot be read
- [ ] Subfolders come through the Filesystem's existing listing, not a new way to read the disk
- [ ] The confirm step shows from and to. A Learned rule is offered only when the core offers it, off until `l` turns it on; otherwise the reason is shown
- [ ] Several matches for a typed name are listed to choose from, and the chosen full path is looked up again; foldaway never guesses
- [ ] A file that changed while the user was choosing is not moved, and the message says so
- [ ] Every ending of the look, the folder check and the fix has its own message, with Recovery's outcome where there is one
- [ ] With the Lock held it is refused with "nothing was changed"
- [ ] Seam tests for browsing, each ending and the Learned rule choice; the subfolder listing is tested in the core
