# 21: Unlocked Session for looking and Record edits

**What to build:** The looking commands (dry run, `why`, `unsorted`, `status`, `log`, `rules learned`) and the Record edits (`review resolve`, `rules learned on/off`) reach the Record only through an unlocked Session, which never takes the Lock and never creates anything.

**Blocked by:** 20

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Session. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [ ] An unlocked Session tells "no Record yet" apart from "the Record cannot be read"; each caller keeps today's behaviour for both (empty record, warn and carry on, or `foldaway: ...` and exit 1)
- [ ] Opening still brings an older database's schema up to date, as today
- [ ] `review resolve` and `rules learned on/off` still save without the Lock and without Recovery
- [ ] Targeted Session tests: an unlocked Session never makes the data folder or the database; an unreadable database is reported as such
- [ ] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [ ] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

Note: Temporary step until ticket 28: raw database access through the Session.
