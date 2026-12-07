# 26: Record: Receipt facts

**What to build:** Each Receipt's facts (moved, put back, left alone by Skip reason with examples, needing review, resolved, unfinished, whether undoable) come from the Record, and the Receipt printer only renders them.

**Blocked by:** 25

**Status:** done

Spec: `.scratch/foldaway/spec-core-reshape.md`, sections: Record. Read GLOSSARY.md and ADRs 0001, 0002 and 0007 first.

- [x] `log` and `log --full` print exactly as today from the Record's Receipt facts
- [x] The "words (detail)" split of stored reason text happens only inside the Record
- [x] Whether a Run is undoable is decided in the Record
- [x] Record tests cover a finished, an interrupted, an undone and an undo Run's facts
- [x] Every existing test passes unchanged, with sanitizers; command text, order within stdout and within stderr, and exit statuses are unchanged
- [x] New code is added beside the old, callers are moved, and the old code is deleted in this ticket (or the ticket names which later ticket deletes it)

## Outcome (2026-12-06)

496/496 tests pass with sanitizers, including 6 new Record tests in `tests/record_receipts_test.cpp`. No existing test
file was edited. `log` and `log --full` text, the order within each stream, and exit statuses are unchanged.

- **Record read** (`src/record.hpp`): `std::vector<ReceiptFacts> Record::receipts() const`, newest first, covering the
  same Runs as before (any Run with a done, undone, planned or needs-review Move). `ReceiptFacts { id, kind, state,
  started_at, undid, groups, moved, put_back, unfinished, left_alone, needs_review, resolved, undoable }`.
  `ReceiptFacts::Group { rule_name, folder, moves }` holds the Moves that count as moved, grouped by Rule and
  destination folder, in planned order. `needs_review` holds only the unresolved Moves.
- **Left alone:** for a finished Run, `left_alone` is the saved Skip counts. For an unfinished Run, its failed Moves are
  tallied from their stored "words (detail)" reason, and that split now happens only in `record.cpp`. The split is the
  same as before: words run up to the first " (". The detail is shown only when the reason ends with ")".
- **Undoable** is decided in the Record: not an undo Run, and `moved > put_back`. The printer just tests
  `facts.undoable`.
- **`SkipTally`** (in `record.hpp`) is the one tally of "reason -> count + up to 3 examples (`name (detail)`)". The
  Record's Receipt facts and `skip_counts(plan, outcome)` in `receipt.cpp` both use it. `skip_counts` stays in
  `receipt.cpp`: it is not old Receipt-reading code but the Mover's finish-time save input. No ticket names it;
  ticket 33 (Tidying: Run), which reshapes the Run's report, is where it belongs if it moves.
- **Printer:** `print_receipt(const ReceiptFacts&, home, full, out)` only renders. `log` in `cli.cpp` reads
  `session->record().receipts()`.
- **Still on the raw database:** `Database::runs_newest_first` stays public, because the Record wraps it and `why`
  still calls it directly. Ticket 27 moves `why` onto the Record. `RunRecord` remains the adapter's row type.
