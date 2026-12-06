# 20: Locked Session for the commands that change files

**What to build:** `run`, `start`, `undo` and `fix` reach foldaway's Record only through a locked Session, which takes the Lock, opens the database and runs Recovery first, and hands back what Recovery found as a value that the CLI prints exactly as today.

**Blocked by:** 19

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Session; Ground rules (failure rule); Testing Decisions. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [ ] A locked Session either creates (data folder and database: `run`, `start`, `fix`'s second look) or opens only if a Record exists (`undo`, `fix`'s first look), in which case with no database it makes nothing, takes no Lock and says so
- [ ] Taking the Lock can give up quietly (timer Run) or with today's message; a Lock that cannot be opened and Recovery that cannot be saved are before-anything errors
- [ ] Recovery's outcome (settled Runs, each Move found moved / not moved / needs review, and whether any needs review) is a value; the CLI renders today's lines from it
- [ ] `fix` still takes the Lock twice, letting it go while the user answers; `start` still holds it through the Backlog question
- [ ] The in-process test fixture exists: a temp home folder and a Session built with the test Filesystem and Clock; targeted Session tests cover Lock held (quiet and loud), Recovery first, open-only-if-exists making nothing
- [ ] Today's command-setup helpers for the Lock, opening and recovering are deleted
- [ ] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [ ] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

Note: Temporary step until ticket 28: the Session may hand out the raw database so callers not yet moved keep working.
