# 40: the "Added Learned rule" line fits a normal terminal

**What to build:** after `fix`, the line "Added Learned rule 1 (.txt -> ~/Documents/Notes): from now on, idle .txt files that no Rule in your rules file matches go there. ..." is about 190 characters, so in a normal-width terminal it wraps in the middle of words ("rule / s file"). Split it into short lines, or shorten it, so it reads well at 80 columns.

**Blocked by:** none

**Status:** ready-for-agent

- [ ] Every line `fix` prints when it adds a Learned rule fits in 80 columns for typical paths, without losing what it says (the rule, where files go, that rules-file Rules win, how to list Learned rules).
- [ ] Check the other long one-line messages the same way (for example the Receipt-saved line) and list any left as they are.
- [ ] Exact-text tests are updated on purpose.

Found by the ticket 18 demo worker (2026-12-06).
