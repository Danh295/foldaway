# One idle time per rule that includes last-opened; settle the prototype's open decisions

The prototype re-check (`docs/research/09-prototype-verdict.md`) showed that macOS does record last-opened dates, that a denied Downloads permission fails silently under launchd, and that browsers leave hidden temp files. This ADR records the five decisions that followed.

- **Last-opened stays in the idle rule.** Idle is the latest of added, modified and last opened, if known. A missing last-opened date is not an error; added and modified decide. Only one file in one app was tested, so nothing may claim last-opened was used when it was unknown.
- **`min_age_days` is replaced by `idle_hours`.** A rule's own `idle_hours` wins, then a top-level `idle_hours` in the rules file, then 24. Whole hours, not negative; 0 means move as soon as the file is settled. Idle is checked by the Planner after a rule matches, not by the RuleEngine, so a matching but not-yet-idle file waits and does not fall through to a later rule. The old "age since modified date" rule condition is gone (ticket 02 code and tests changed to match).
- **A learned rule stays after `undo` of its `fix` Run.** Undo reverses file moves, never your rules. Undo prints one line naming the rule and how to turn it off. Undoing a `fix` Run still returns the file to where foldaway first found it.
- **Unfinished downloads** are names ending `.crdownload`, `.download`, `.part`, `.partial` or `.tmp`, and hidden `.com.<vendor>.<Browser>.*` files. Only the Brave pattern was observed; the rest is general knowledge. The quarantine-value change is not used as a finished signal (a guess). The list sits in one place so adding a browser is a one-line change. The idle time covers misses.
- **A permission error (EPERM) on a Source folder** makes `run` record an error and move nothing. `status` shows the last error, its time, and a "try" message: run `foldaway run` once in a terminal, or grant access in System Settings. How to restore permission for an unbundled binary is untested, so the ticket for the timer includes a manual check on a real `brew services` install before v0.1.

## Consequences

- Config gains a top-level `idle_hours` and a per-rule `idle_hours`; `min_age_days` is now an unknown field and `rules check` reports it.
- The Planner, not the RuleEngine, owns the idle check and needs added, modified and last-opened dates.
- The spec and tickets 03-18 are rewritten next to match this ADR and ADR 0005.
