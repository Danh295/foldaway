// Undo (ticket 08): the Mover moving files back along the reverse of an earlier Run's done Moves, with the same
// intent-record protocol as a sort Run (ADR 0001) and the same exclusive rename (ADR 0002).
#include <algorithm>
#include <map>

#include "mover.hpp"
#include "record.hpp"

namespace foldaway {

const char* describe(UndoSkip reason) {
  switch (reason) {
    case UndoSkip::file_gone: return "file is no longer where it was moved";
    case UndoSkip::file_changed: return "file changed since it was moved";
    case UndoSkip::original_folder_gone: return "original folder is gone";
    case UndoSkip::original_taken: return "original path is taken";
    case UndoSkip::different_disk: return "different disk";
    case UndoSkip::move_failed: return "move failed";
  }
  return "unknown";
}

std::size_t UndoOutcome::moved_back() const {
  return static_cast<std::size_t>(std::count_if(moves.begin(), moves.end(), [](const UndoMoveOutcome& m) {
    return m.done;
  }));
}

namespace {

// What an undo Run left alone, one SkipCount per reason, for its Receipt.
std::vector<SkipCount> undo_skip_counts(const UndoOutcome& outcome) {
  std::vector<SkipCount> counts;
  std::map<std::string, std::size_t> index;
  for (const UndoMoveOutcome& m : outcome.moves) {
    if (!m.skip) continue;
    auto [it, added] = index.try_emplace(describe(*m.skip), counts.size());
    if (added) counts.push_back({.reason = describe(*m.skip), .count = 0, .examples = {}});
    SkipCount& skip = counts[it->second];
    ++skip.count;
    if (skip.examples.size() < SkipCount::kExamples) {
      std::string example = m.from.filename().string();
      if (!m.detail.empty()) example += " (" + m.detail + ")";
      skip.examples.push_back(std::move(example));
    }
  }
  return counts;
}

}  // namespace

UndoOutcome Mover::undo(std::optional<std::int64_t> run) {
  UndoOutcome outcome;
  // Which Run: the one asked for, unless there is none or it is an undo; or the latest with files left to put back.
  const Record record(database_);
  std::int64_t run_id = 0;
  if (run) {
    const std::optional<RunKind> kind = record.run_kind(*run);
    if (!kind) {
      outcome.kind = UndoOutcome::Kind::no_such_run;
      return outcome;
    }
    if (*kind == RunKind::undo) {
      outcome.kind = UndoOutcome::Kind::is_an_undo;
      return outcome;
    }
    run_id = *run;
  } else {
    const std::optional<std::int64_t> latest = record.latest_undoable_run();
    if (!latest) {
      outcome.kind = UndoOutcome::Kind::no_such_run;
      return outcome;
    }
    run_id = *latest;
  }
  outcome.undoing = run_id;
  UndoableMoves undoable = database_.undoable_moves(run_id);
  outcome.unsettled = std::move(undoable.unsettled);
  if (undoable.done.empty()) {
    // Nothing to move back: no Run, no record. With nothing unsettled either, every file it moved is already back.
    if (outcome.unsettled.empty()) outcome.kind = UndoOutcome::Kind::nothing_left;
    return outcome;
  }

  // The intent record: every reverse Move saved as planned, in one transaction, before any file is touched. Each
  // goes from where the file was put back to where it came from, expecting the identity it had when it was moved. A
  // fix Move goes back to where foldaway first found the file (story 43), not to where it was just before the fix.
  std::vector<PlannedMove> planned;
  for (const DoneMove& m : undoable.done) {
    planned.push_back({m.destination, m.put_back, m.rule_name, m.rule_frozen, m.identity, m.id, std::nullopt, std::nullopt});
  }
  std::vector<std::int64_t> move_ids;
  const std::int64_t undo_run = database_.start_run(RunKind::undo, clock_.now(), planned, move_ids);

  try {
    for (std::size_t i = 0; i < undoable.done.size(); ++i) {
      outcome.moves.push_back({.from = undoable.done[i].destination, .to = undoable.done[i].put_back});
      move_back(outcome.moves.back(), undoable.done[i], move_ids[i]);
    }
    const bool any_needs_review = std::any_of(outcome.moves.begin(), outcome.moves.end(),
                                              [](const UndoMoveOutcome& m) { return m.needs_review; });
    if (outcome.moved_back() == 0 && !any_needs_review) {
      database_.forget_run(undo_run);  // nothing moved back: the pass leaves no record
    } else {
      database_.finish_run(undo_run, clock_.now(), undo_skip_counts(outcome));
      outcome.run_id = undo_run;
    }
  } catch (const DatabaseError& e) {
    // As in a sort Run: no more files are moved, what moved is still reported, and the Run stays "running".
    outcome.database_error = e.what();
    std::erase_if(outcome.moves, [](const UndoMoveOutcome& m) { return !m.done && !m.skip && !m.needs_review; });
    outcome.run_id = undo_run;
  }
  return outcome;
}

void Mover::move_back(UndoMoveOutcome& outcome, const DoneMove& original, std::int64_t move_id) {
  outcome.move_id = move_id;
  const auto refuse = [&](UndoSkip reason, std::string detail) {
    outcome.skip = reason;
    outcome.detail = std::move(detail);
    std::string text = describe(reason);
    if (!outcome.detail.empty()) text += " (" + outcome.detail + ")";
    database_.mark_failed(move_id, text, clock_.now());
  };
  // The file must be the very one that was moved: same disk, inode, size and modified time to the nanosecond.
  const auto is_the_file = [&]() -> std::optional<UndoSkip> {
    const std::optional<FileState> now = filesystem_.file_state(outcome.from);
    if (!now) return UndoSkip::file_gone;
    if (*now != original.identity) return UndoSkip::file_changed;
    return std::nullopt;
  };

  if (const auto reason = is_the_file()) return refuse(*reason, "");
  // The folder it came from is never made again: if it is gone, the user removed it, and putting a file back would
  // recreate something they took away.
  const std::filesystem::path folder = outcome.to.parent_path();
  if (!filesystem_.folder_identity(folder)) return refuse(UndoSkip::original_folder_gone, "");
  if (filesystem_.exists(outcome.to)) return refuse(UndoSkip::original_taken, "");
  // Again, just before the rename, so as little time as possible passes between the check and the move.
  if (const auto reason = is_the_file()) return refuse(*reason, "");

  const std::error_code error = filesystem_.rename_exclusive(outcome.from, outcome.to);
  if (!error) {
    outcome.done = true;  // before the record, so a failing write still reports the file as moved back
    database_.mark_reversed(move_id, original.id, clock_.now());
    return;
  }
  if (!rename_error_is_known_safe(error)) {
    outcome.needs_review = true;
    outcome.detail = "the system gave an unexpected error: " + error.message();
    database_.mark_needs_review(move_id, outcome.detail, clock_.now());
    return;
  }
  // Undo never looks for another name: a taken original path is left for the user.
  if (error == std::errc::file_exists) return refuse(UndoSkip::original_taken, "");
  if (error == std::errc::cross_device_link) return refuse(UndoSkip::different_disk, "");
  return refuse(UndoSkip::move_failed, error.message());
}

}  // namespace foldaway
