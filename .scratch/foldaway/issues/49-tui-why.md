# 49: Why, for a chosen or typed file

**What to build:** `w` on any file in any list explains it: what happened to it, and what a Run would do with it now. `/` takes a typed name or path, for files no list shows.

**Blocked by:** 43 Pending, Unsorted, Learned rules and Rules tabs, 47 Run now from the TUI

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-tui.md`, sections: Actions (Why, Type a file). Read GLOSSARY.md and ADRs 0007 and 0008 first. Try it by hand only in a throwaway home folder, never the real one (spec, Further Notes).

- [ ] The answer says as much as the CLI's `why`, with a spinner during the readiness wait; Esc leaves without waiting for it
- [ ] `/` takes what the CLI takes, a path or a bare name; Enter shows `why`
- [ ] Every matching file's story is shown, and no match or an unread Source folder is said as in the CLI
- [ ] Typed text can be edited, including accented letters and emoji, and is escaped where it is shown again
- [ ] While typing, letter keys go into the text and trigger no action
- [ ] It works while the Lock is held, since it takes none
- [ ] `w` with no file chosen says what to choose first
- [ ] Seam tests for each kind of answer and for typing
