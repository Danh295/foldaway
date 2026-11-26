# 22: Saved position experiment (stretch)

**What to build:** Measure whether catching up from a saved event position beats a full scan. Stretch.

**Blocked by:** 21 Real FSEvents adapter

**Status:** needs-triage

- [ ] The decision rule is fixed in advance: replay ships only if it is at least five times faster than a full scan at 100,000 files; otherwise the full scan stays and the measurement is the published result.
- [ ] The position is saved only after the matching state is committed and only past files that are settled and handled.
