#include "mover.hpp"

#include <algorithm>
#include <cerrno>
#include <system_error>

#include "idle.hpp"
#include "receipt.hpp"

namespace foldaway {
namespace {

// A Move's reason as saved in the Journal: the Skip reason's words, then any detail in brackets.
std::string reason_text(SkipReason reason, const std::string& detail) {
  std::string text = describe(reason);
  if (!detail.empty()) text += " (" + detail + ")";
  return text;
}

}  // namespace

bool rename_error_is_known_safe(std::error_code error) {
  if (error.category() != std::generic_category() && error.category() != std::system_category()) return false;
  switch (error.value()) {
    case EEXIST:
    case EXDEV:
    case ENOTSUP:
    case EOPNOTSUPP:  // macOS has both; either means the disk refused the exclusive rename outright
    case EPERM:
    case EACCES:
    case ENOENT:
    case ENAMETOOLONG:
    // Also refused by the kernel before anything is touched (user decision on ticket 08): a read-only disk, a path
    // part that is not a folder, a folder in the way, a bad argument, a loop of links, too many links.
    case EROFS:
    case ENOTDIR:
    case EISDIR:
    case EINVAL:
    case ELOOP:
    case EMLINK:
      return true;
    default:
      return false;
  }
}

std::size_t RunOutcome::moved_count() const {
  return static_cast<std::size_t>(std::count_if(moves.begin(), moves.end(), [](const MoveOutcome& m) {
    return m.done;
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
                       frozen_rule(*d->rule, idle_hours_for(*d->rule, rules)), *d->settled_as, std::nullopt, std::nullopt,
                       std::nullopt});
  }
  std::vector<std::int64_t> move_ids;
  const std::int64_t run_id = database_.start_run(RunKind::sort, clock_.now(), planned, move_ids);

  created_.clear();
  source_folders_ = plan.source_folders;
  try {
    for (std::size_t i = 0; i < moving.size(); ++i) {
      outcome.moves.push_back(MoveOutcome{.decision = moving[i]});
      move_one(outcome.moves.back(), move_ids[i], rules);
    }
    const bool any_needs_review =
        std::any_of(outcome.moves.begin(), outcome.moves.end(), [](const MoveOutcome& m) { return m.needs_review; });
    // A Move the system refused ("move failed") keeps the Run even when nothing moved (ticket 12, user decision), so
    // `status` can say why the timer moves nothing; `log` and `undo` pass over a Run with no Move that happened.
    const bool any_move_failed = std::any_of(outcome.moves.begin(), outcome.moves.end(), [](const MoveOutcome& m) {
      return m.skip == SkipReason::move_failed;
    });
    if (outcome.moved_count() == 0 && !any_needs_review && !any_move_failed) {
      // Every Move was refused by its last check (to be tried again), so no file changed: the pass leaves no record.
      database_.forget_run(run_id);
    } else {
      // What was left alone is saved in the same write that finishes the Run, so a finished Run's Receipt is whole.
      database_.finish_run(run_id, clock_.now(), skip_counts(plan, outcome));
      outcome.run_id = run_id;
      if (outcome.moved_count() == 0 && !any_needs_review) {
        // Only this latest Run of failures is kept. Best effort: this Run is already recorded whole, so a failure to
        // tidy the earlier ones is left for the next such Run.
        try {
          database_.forget_earlier_failed_runs(run_id);
        } catch (const DatabaseError&) {
        }
      }
    }
  } catch (const DatabaseError& e) {
    // The record can no longer be written, so no more files are moved. What already moved is still reported, and
    // the Run stays "running" in the record for recovery to settle.
    outcome.database_error = e.what();
    std::erase_if(outcome.moves, [](const MoveOutcome& m) { return !m.done && !m.skip && !m.needs_review; });
    outcome.run_id = run_id;
  }
  return outcome;
}

std::optional<SkipReason> Mover::changed_since_plan(const Decision& decision, const RulesFile& rules, Depth depth,
                                                    std::string& detail) const {
  // The Source folder: a folder swapped in under the same name holds other files, whatever their names.
  if (const auto now = filesystem_.folder_identity(decision.source_folder); now != decision.source_folder_seen) {
    detail = now ? "the Source folder" : "the Source folder is gone";
    return SkipReason::folder_changed;
  }
  // The file itself: still there, with the size, modified time and identity the readiness check saw. Asked first for
  // the plainest reason (a changed file is also no longer idle), and again last, just before the rename.
  if (!filesystem_.file_state(decision.source)) {
    detail = "gone or unreadable";
    return SkipReason::unreadable_file;
  }
  if (!planner_.still_settled(decision)) {
    detail = "changed since it was checked";
    return SkipReason::still_downloading;
  }
  // Still idle, with its dates read again (it may have been opened since). Skipped between "name (N)" attempts, as
  // reading the last-opened date asks Spotlight, which is slow, and a few milliseconds cannot make a file not idle
  // unless it is touched, which the settled check below sees.
  if (depth == Depth::full) {
    const std::optional<FileDates> dates = filesystem_.file_dates(decision.source);
    if (!dates) {
      detail = "gone or unreadable";
      return SkipReason::unreadable_file;
    }
    IdleVerdict verdict = idle_verdict(*dates, idle_hours_for(*decision.rule, rules), clock_.now());
    if (verdict.state != IdleState::idle) {
      detail = std::move(verdict.detail);
      return verdict.state == IdleState::waiting ? SkipReason::not_idle_yet : SkipReason::date_in_future;
    }
  }
  // The destination: the Plan's own checks again, then the folder itself.
  const std::filesystem::path folder = decision.destination.parent_path();
  if (const auto problem = planner_.destination_problem(
          decision.source_folder_seen, filesystem_.disk_of(decision.source_folder), folder, source_folders_, detail)) {
    return problem;
  }
  // The nearest folder that exists at or above the destination must be the one the Plan saw (so a replaced
  // "~/Sorted" is noticed even while "~/Sorted/PDFs" does not exist yet), unless this Run made it.
  const Planner::ExistingFolder now = planner_.nearest_existing_folder(folder);
  const bool same = (now.path == decision.destination_anchor && now.identity == decision.destination_anchor_seen) ||
                    (now.identity && created_.contains(*now.identity));
  if (!same) {
    detail = "the destination folder";
    return SkipReason::folder_changed;
  }
  // Last, so nothing slow comes between it and the rename: the file still has the size, modified time and identity
  // the readiness check saw, which the intent record holds.
  if (!planner_.still_settled(decision)) {
    detail = "changed since it was checked";
    return SkipReason::still_downloading;
  }
  return std::nullopt;
}

void Mover::move_one(MoveOutcome& outcome, std::int64_t move_id, const RulesFile& rules) {
  const Decision& decision = *outcome.decision;
  outcome.destination = decision.destination;
  outcome.move_id = move_id;
  const auto refuse = [&](SkipReason reason, std::string detail) {
    // The reason is kept before it is saved, so it is still reported if saving it fails.
    outcome.skip = reason;
    outcome.detail = std::move(detail);
    database_.mark_failed(move_id, reason_text(reason, outcome.detail), clock_.now());
  };

  std::string detail;
  if (const auto reason = changed_since_plan(decision, rules, Depth::full, detail)) return refuse(*reason, detail);

  // Missing destination folders are made, never removed. Every folder this Run made is remembered, so its later
  // Moves into it, or into a folder above it, are not taken for a change since planning. A folder someone else made
  // in the meantime is not remembered, so the check before the rename refuses it.
  const std::filesystem::path folder = decision.destination.parent_path();
  std::vector<std::filesystem::path> made;
  const std::error_code made_error = filesystem_.create_folders(folder, made);
  for (const std::filesystem::path& at : made) {
    if (const auto id = filesystem_.folder_identity(at)) created_.insert(*id);
  }
  if (made_error) return refuse(SkipReason::move_failed, "cannot make the destination folder: " + made_error.message());

  // The rename itself finds a free name by refusing to replace anything: first the name the Plan predicted, then
  // "name (2)", "name (3)" and so on. The record names each path before the rename that tries it, so a stop at any
  // moment leaves the file either where it was or at the recorded path. The file and both folders are checked again
  // right before every attempt, as time passes between attempts.
  const std::string name = decision.source.filename().string();
  std::filesystem::path candidate = decision.destination;
  int counter = 1;
  while (true) {
    if (candidate != outcome.destination) {
      database_.set_destination(move_id, candidate);
      outcome.destination = candidate;
    }
    if (const auto reason = changed_since_plan(decision, rules, Depth::quick, detail)) return refuse(*reason, detail);
    const std::error_code error = filesystem_.rename_exclusive(decision.source, candidate);
    if (!error) {
      outcome.done = true;  // before the record, so a failing write still reports the file as moved
      database_.mark_done(move_id, clock_.now());
      return;
    }
    if (error == std::errc::cross_device_link) return refuse(SkipReason::different_disk, "");
    if (error == std::errc::not_supported) {
      // Some disks (exFAT, FAT, some network shares) cannot rename without the risk of replacing a file.
      return refuse(SkipReason::move_failed, "this disk cannot move a file without risking replacing another");
    }
    if (!rename_error_is_known_safe(error)) {
      // The file may have moved, so it is neither failed nor tried again: a person looks (spec: never guess).
      outcome.needs_review = true;
      outcome.detail = "the system gave an unexpected error: " + error.message();
      database_.mark_needs_review(move_id, outcome.detail, clock_.now());
      return;
    }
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
