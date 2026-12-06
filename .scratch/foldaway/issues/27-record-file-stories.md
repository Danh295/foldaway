# 27: Record: a file's story and "a file foldaway moved"

**What to build:** `why`'s history (each Move by current or earlier path or name, fix chains joined, put back by Run N, needs review, unfinished, failed) and `fix`'s "is this a file foldaway moved, by which Move" come from the Record.

**Blocked by:** 25

**Status:** ready-for-agent

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Record. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [ ] The fix-chain reconstruction moves from `why` into the Record; `why` prints exactly as today
- [ ] `fix` asks the Record whether the file is one foldaway moved instead of combining raw rows with its own checks
- [ ] Record tests cover a fix chain, an undone Move, a bare-name match with several stories, and a hard link not taken for the moved file
- [ ] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [ ] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)
