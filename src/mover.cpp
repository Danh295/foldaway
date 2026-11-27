#include "mover.hpp"

#include <algorithm>
#include <system_error>

#include "idle.hpp"

namespace foldaway {
namespace {

// A Move's reason as saved in the Journal: the Skip reason's words, then any detail in brackets.
std::string reason_text(SkipReason reason, const std::string& detail) {
  std::string text = describe(reason);
  if (!detail.empty()) text += " (" + detail + ")";
  return text;
}

}  // namespace

std::size_t RunOutcome::moved_count() const {
  return static_cast<std::size_t>(std::count_if(moves.begin(), moves.end(), [](const MoveOutcome& m) {
    return m.moved();
  }));
}

RunOutcome Mover::carry_out(const Plan& plan, const RulesFile& rules) {
  RunOutcome outcome;
  std::vector<const Decision*> moving;
  for (const Decision& d : plan.decisions) {
    // A Decision that moves always has these from the Planner; one without them is left out rather than guessed at.
    if (d.moves() && d.rule && d.settled_as) moving.push_back(&d);
  }
  if (moving.empty()) return outcome;  // nothing to move: no Run, no record

  // The intent record: every Move saved as planned, in one transaction, before any file is touched.
  std::vector<PlannedMove> planned;
  for (const Decision* d : moving) {
    planned.push_back({d->source, d->destination, d->rule_name,
                       frozen_rule(*d->rule, idle_hours_for(*d->rule, rules)), *d->settled_as});
  }
  std::vector<std::int64_t> move_ids;
  const std::int64_t run_id = database_.start_run(RunKind::sort, clock_.now(), planned, move_ids);

  created_.clear();
  for (std::size_t i = 0; i < moving.size(); ++i) outcome.moves.push_back(move_one(*moving[i], move_ids[i], rules));

  if (outcome.moved_count() == 0) {
    // Every Move was refused by its last check, so no file changed: the pass leaves no record.
    database_.forget_run(run_id);
  } else {
    database_.finish_run(run_id, clock_.now());
    outcome.run_id = run_id;
  }
  return outcome;
}

std::optional<SkipReason> Mover::changed_since_plan(const Decision& decision, const RulesFile& rules,
                                                    std::string& detail) const {
  // The Source folder: a folder swapped in under the same name holds other files, whatever their names.
  if (filesystem_.folder_identity(decision.source_folder) != decision.source_folder_seen) {
    detail = "the Source folder";
    return SkipReason::folder_changed;
  }
  // The file itself: same size, modified time and identity as at the readiness check.
  if (!planner_.still_settled(decision)) {
    detail = "changed since it was checked";
    return SkipReason::still_downloading;
  }
  // Still idle, with its dates read again (it may have been opened since).
  const std::optional<FileDates> dates = filesystem_.file_dates(decision.source);
  if (!dates) return SkipReason::unreadable_file;
  IdleVerdict verdict = idle_verdict(*dates, idle_hours_for(*decision.rule, rules), clock_.now());
  if (verdict.state != IdleState::idle) {
    detail = std::move(verdict.detail);
    return verdict.state == IdleState::waiting ? SkipReason::not_idle_yet : SkipReason::date_in_future;
  }
  // The destination: the Plan's own checks again, then the folder itself.
  const std::filesystem::path folder = decision.destination.parent_path();
  if (const auto problem = planner_.destination_problem(decision.source_folder_seen,
                                                        filesystem_.disk_of(decision.source_folder), folder)) {
    return problem;
  }
  const std::optional<FolderIdentity> now = filesystem_.folder_identity(folder);
  const bool same = decision.destination_folder_seen ? now == decision.destination_folder_seen
                                                     : !now || created_.contains(*now);
  if (!same) {
    detail = "the destination folder";
    return SkipReason::folder_changed;
  }
  return std::nullopt;
}

MoveOutcome Mover::move_one(const Decision& decision, std::int64_t move_id, const RulesFile& rules) {
  MoveOutcome outcome;
  outcome.decision = &decision;
  outcome.destination = decision.destination;
  const auto refuse = [&](SkipReason reason, std::string detail) {
    database_.mark_failed(move_id, reason_text(reason, detail), clock_.now());
    outcome.skip = reason;
    outcome.detail = std::move(detail);
    return outcome;
  };

  std::string detail;
  if (const auto reason = changed_since_plan(decision, rules, detail)) return refuse(*reason, detail);

  // Missing destination folders are made, never removed.
  const std::filesystem::path folder = decision.destination.parent_path();
  if (const std::error_code error = filesystem_.create_folders(folder)) {
    return refuse(SkipReason::move_failed, "cannot make the destination folder: " + error.message());
  }
  if (const auto id = filesystem_.folder_identity(folder)) created_.insert(*id);

  // The rename itself finds a free name by refusing to replace anything: first the name the Plan predicted, then
  // "name (2)", "name (3)" and so on. The record names each path before the rename that tries it, so a stop at any
  // moment leaves the file either where it was or at the recorded path.
  const std::string name = decision.source.filename().string();
  std::filesystem::path candidate = decision.destination;
  int counter = 1;
  while (true) {
    if (candidate != outcome.destination) {
      database_.set_destination(move_id, candidate);
      outcome.destination = candidate;
    }
    const std::error_code error = filesystem_.rename_exclusive(decision.source, candidate);
    if (!error) {
      database_.mark_done(move_id, clock_.now());
      return outcome;
    }
    if (error == std::errc::cross_device_link) return refuse(SkipReason::different_disk, "");
    if (error != std::errc::file_exists) return refuse(SkipReason::move_failed, error.message());
    // Taken: the next counter, skipping the one the Plan predicted (already tried).
    do {
      ++counter;
    } while (counter <= kMaxCounter && folder / with_counter(name, counter) == decision.destination);
    if (counter > kMaxCounter) return refuse(SkipReason::name_collision_unresolved, "");
    candidate = folder / with_counter(name, counter);
  }
}

}  // namespace foldaway
