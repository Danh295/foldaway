# 13: README and demo script for the core

**What to build:** A visitor (an interviewer) can understand and see what Stowaway does in two minutes: positioning, a demo script that reproduces the crash story, honest limits, and how to build and test. This marks the shippable core.

**Blocked by:** 09 Recovery for `undo`, and the `review` command; 11 `search` finds files by current or original path; 12 `why` explains a file

**Status:** ready-for-agent

- [ ] The README states the positioning, the commands, the safety rules (never deletes, never overwrites), and the limits (same disk only, top-level only, heuristic readiness, no power-loss claim).
- [ ] A demo script: kill the program right after the rename, restart, find the file by its old name, undo it, and show an occupied old path making undo refuse with both files intact.
- [ ] Build, test, and sanitizer instructions are correct and were run from a clean checkout.
- [ ] The name clash noted in the spec is decided (keep or rename) before the README is final.
- [ ] No performance claims appear that were not measured.
