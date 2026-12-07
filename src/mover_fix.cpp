// fix (ticket 14): the Mover moving one file where the user said, as its own Run, with the same intent-record protocol
// as a sort Run (ADR 0001) and the same exclusive rename (ADR 0002).
#include "mover.hpp"
#include "record.hpp"

namespace foldaway {

FixOutcome Mover::fix(const FixRequest& request) {
  FixOutcome outcome;
  const std::string name = request.source.filename().string();
  outcome.destination = request.folder / name;

  // The done Move that left the file where it is, if foldaway put it there: the fix replaces it, and undo puts the file
  // back where foldaway first found it (story 43), not here. None for a file still in a Source folder.
  std::optional<std::filesystem::path> put_back;
  std::optional<std::int64_t> fixes;
  if (const std::optional<MoveOfFile> move =
          Record(database_).move_that_left_it_here(filesystem_, request.source, request.identity)) {
    put_back = move->put_back;
    fixes = move->id;
  }

  // The intent record, before the file is touched.
  const std::vector<PlannedMove> planned{{request.source, outcome.destination, "fix", frozen_fix(request.folder),
                                          request.identity, std::nullopt, put_back, fixes}};
  std::vector<std::int64_t> move_ids;
  const std::int64_t run_id = database_.start_run(RunKind::fix, clock_.now(), planned, move_ids);
  outcome.move_id = move_ids.at(0);

  const auto refuse = [&](SkipReason reason, std::string detail) {
    outcome.skip = reason;
    outcome.detail = std::move(detail);
    std::string text = describe(reason);
    if (!outcome.detail.empty()) text += " (" + outcome.detail + ")";
    database_.mark_failed(outcome.move_id, text, clock_.now());
  };
  // The very file the user was asked about: same disk, inode, size and modified time to the nanosecond.
  const auto changed = [&]() -> bool {
    const std::optional<FileState> now = filesystem_.file_state(request.source);
    if (now == request.identity) return false;
    refuse(now ? SkipReason::still_downloading : SkipReason::unreadable_file,
           now ? "changed since you were asked" : "gone or unreadable");
    return true;
  };

  try {
    [&] {
      if (changed()) return;
      std::vector<std::filesystem::path> made;
      if (const std::error_code error = filesystem_.create_folders(request.folder, made)) {
        return refuse(SkipReason::move_failed, "cannot make the destination folder: " + error.message());
      }
      std::filesystem::path candidate = outcome.destination;
      for (int counter = 1;;) {
        if (candidate != outcome.destination) {
          database_.set_destination(outcome.move_id, candidate);
          outcome.destination = candidate;
        }
        if (changed()) return;
        const std::error_code error = filesystem_.rename_exclusive(request.source, candidate);
        if (!error) {
          outcome.done = true;  // before the record, so a failing write still reports the file as moved
          database_.mark_done(outcome.move_id, clock_.now());
          return;
        }
        if (error == std::errc::cross_device_link) return refuse(SkipReason::different_disk, "");
        if (error == std::errc::not_supported) {
          return refuse(SkipReason::move_failed, "this disk cannot move a file without risking replacing another");
        }
        if (!rename_error_is_known_safe(error)) {
          outcome.needs_review = true;
          outcome.detail = "the system gave an unexpected error: " + error.message();
          database_.mark_needs_review(outcome.move_id, outcome.detail, clock_.now());
          return;
        }
        if (error != std::errc::file_exists) return refuse(SkipReason::move_failed, error.message());
        if (++counter > kMaxCounter) return refuse(SkipReason::name_collision_unresolved, "");
        candidate = request.folder / with_counter(name, counter);
      }
    }();
    if (!outcome.done && !outcome.needs_review) {
      database_.forget_run(run_id);  // the file was left alone: the pass leaves no record
    } else {
      database_.finish_run(run_id, clock_.now(), {});
      outcome.run_id = run_id;
    }
  } catch (const DatabaseError& e) {
    // As in a sort Run: the Run stays "running" for recovery to settle.
    outcome.database_error = e.what();
    outcome.run_id = run_id;
  }
  return outcome;
}

}  // namespace foldaway
