# Future ideas

Stretch work taken out of the ticket tracker on 2026-12-06 (user decision): the core program, its architecture,
a TUI and a GUI come first. Each was a ticket under `.scratch/foldaway/issues/` (19 to 22); the notes below keep
what they said. Turn one back into a ticket only when it is wanted.

## Search by old path

`foldaway search <text>` finds a file by its current or any earlier name or path (Search history). Only if users
ask.
- Names and paths are NFC-normalized so accented names match; user input is treated as plain text; document
  contents are not indexed.
- Results show current path, original path, rule and Run, and say they reflect what foldaway last saw.
- Works while a Run is going.

## `watch` with a fake watcher

`foldaway watch` sorts files as they arrive, driven by a FakeWatcher in tests. Only if users ask for faster moves
(ADR 0005).
- A Watcher interface with FakeWatcher; callbacks only enqueue paths and a single worker hands them to the Planner.
- Starts the watcher, then does a full scan, queues changes during the scan and serializes work; unsettled files
  are re-checked on a timer.
- Dropped or invalid history forces a full scan; while it runs the lock refuses other file-changing commands.

## Real FSEvents adapter (needs `watch` first)

`watch` works against the real system folder events.
- FSEventsWatcher on a dispatch queue with file-level, coalesced events; destination folders excluded.
- Real-event tests on a temporary folder; a periodic full scan stays as the backstop.

## Saved position experiment (needs the FSEvents adapter)

Measure whether catching up from a saved event position beats a full scan.
- The decision rule is fixed in advance: replay ships only if it is at least five times faster than a full scan at
  100,000 files; otherwise the full scan stays and the measurement is the published result.
- The position is saved only after the matching state is committed and only past files that are settled and
  handled.
