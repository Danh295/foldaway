# 13: README and demo script for the core

**What to build:** A visitor (a terminal Mac user, or an interviewer) can understand and see what Foldaway does in two minutes: positioning, a demo script that reproduces the crash story, honest limits, and how to build and test. This marks the shippable core.

**Blocked by:** 09 Recovery for `undo`, and the `review` command; 11 `search` finds files by current or original path; 12 `why` explains a file; 14 `watch` loop; 15 Real FSEvents adapter; 17 Homebrew tap and launchd

**Status:** ready-for-agent

- [ ] The README states the positioning, the commands, the safety rules (never deletes, never overwrites), and the limits (same disk only, top-level only, heuristic readiness, no power-loss claim).
- [ ] A demo script: kill the program right after the rename, restart, find the file by its old name, undo it, and show an occupied old path making undo refuse with both files intact.
- [ ] Build, test, and sanitizer instructions are correct and were run from a clean checkout.
- [ ] The README uses the name Foldaway and the MIT license (ADR 0004).
- [ ] A short comparison explains why not Smart Folders, Folder Actions, Shortcuts, organize, Maid or Hazel, using only facts cited in `docs/research/06-differentiation.md`, and says what Foldaway does not do.
- [ ] The headline is "the Downloads sorter you can leave running"; every claim under it is backed by a passing test.
- [ ] No performance claims appear that were not measured.
