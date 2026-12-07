# Build a TUI and a GUI, and use foldaway myself, before inviting outside users

On 2026-12-06 the user decided that foldaway gets no outside users for now. They use it themselves, keep the core program simple to operate, and build a full TUI and at least a working GUI before inviting anyone. This replaces the audience part of [ADR 0005](0005-idle-sweep-receipt-undo.md), which aimed v0.1 at terminal-comfortable Mac users through the CLI alone. Its workflow (idle files, Receipts, undo, `fix`, Learned rules), MIT licence and Homebrew distribution still stand. Its 1-2 month budget no longer fits, and no new budget has been set.

## Consequences

- The core is reshaped first so that the CLI, the TUI and the GUI all sit on the same seam. Commands return reports instead of printing, and the CLI is one adapter that renders them. Opening the Record, taking the Lock and running Recovery happen in one place. A surface takes the Lock only for each action, so the 30-minute timer is never turned away by a TUI that is just open.
- Ticket 17 (the user validation session) waits until the TUI and GUI exist.
