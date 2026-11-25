# Move idle files by themselves, show a receipt, and make everything undoable; the project is renamed foldaway

Research on why people quit file organizers (`docs/research/07-friction-and-ux.md`) found three causes: rules fail silently, rules are costly to write and keep up, and people do not trust a tool that moves files in the background. We therefore change the product's centre from "rules plus crash recovery" to a workflow that earns trust through visibility and reversibility, not permission: foldaway moves only **idle files** by itself, every run that moves something leaves a **receipt**, `undo` reverses a run, and `fix` repairs one wrong move and can offer a learned rule. The README headline is: "foldaway tidies your Downloads once you're done with them, shows you what it moved, and puts anything back."

This replaces the headline, budget and milestones of [ADR 0004](0004-real-users-first-leave-it-running.md). Its audience (terminal-comfortable Mac users, first developers and CS students), MIT licence, Homebrew distribution and the rule of competing on demonstrated behaviour still stand. The project is renamed from Tidemark to foldaway because Tidemark clashed with a small directory-diff tool on PyPI and crates.io.

## Considered options

- **Approval inbox.** Foldaway would propose each move and wait. Rejected: asking for a decision per file recreates the upkeep chore people quit over, and the user judged it too slow.
- **Watcher in the first release.** Chosen at first, then reversed. Because a file moves only after 24 idle hours, reacting the instant it arrives gains nothing: a 30-minute timer moves it at most 30 minutes after it turns idle. A watcher is the riskiest code (missed events, permissions) and costs about two of eight weeks, so it becomes a stretch goal, built only if users ask for faster moves. Apple's own guide says a watcher needs a periodic full scan as a backstop, so the timer would be needed anyway.

## Consequences

- The budget is 1-2 months, with Claude writing all the code including the rule matcher; the "learn by writing small pieces" workflow is dropped.
- `run` is idempotent and never asks questions; only `start`, `fix` and `run --backlog` ask. A `run` that moves nothing leaves no record.
- Setup is `foldaway start`: a dry-run summary and one y/N on the backlog. It ends by printing `brew services start foldaway`; foldaway never edits launchd itself.
- One lock file keeps a single run going at a time; scheduled runs skip quietly when it is taken.
- Learned rules live in the database, not in the rules file, so a person's hand-written rules stay the only thing they must maintain.
- The intent-record move protocol, undo and crash recovery from ADRs 0001 and 0002 are unchanged and become quiet engineering behind the receipt.
- A prototype tested three unknowns before the receipt milestone. Results are in `docs/research/09-prototype-verdict.md` and the decisions that followed are in [ADR 0006](0006-idle-time-and-prototype-decisions.md): macOS does record last-opened dates (so the idle rule keeps them); a launchd-started program can read `~/Downloads` but a missing permission fails silently; notifications are best effort.
