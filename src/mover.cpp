#include "mover.hpp"

#include <algorithm>
#include <cerrno>
#include <map>
#include <system_error>

#include "record.hpp"

namespace foldaway {
namespace {

// A Move's reason as saved in the Journal: the Skip reason's words, then any detail in brackets.
std::string reason_text(SkipReason reason, const std::string& detail) {
  std::string text = describe(reason);
  if (!detail.empty()) text += " (" + detail + ")";
  return text;
}

// What a Run left alone, one SkipCount per Skip reason in order of first appearance: the items the Plan left alone
// and the Moves the Mover's last check refused. Saved with the Run (finish_run), since a rescan cannot recover it.
std::vector<SkipCount> skip_counts(const Plan& plan, const RunOutcome& outcome) {
  std::map<const Decision*, const MoveOutcome*> by_decision;
  for (const MoveOutcome& m : outcome.moves) by_decision[m.decision] = &m;
  SkipTally tally;
  for (const Decision& d : plan.decisions) {
    if (d.skip) {
      tally.add(describe(*d.skip), d.source.filename().string(), d.detail);
      continue;
    }
    const auto it = by_decision.find(&d);
    if (it != by_decision.end() && it->second->skip) {
      tally.add(describe(*it->second->skip), d.source.filename().string(), it->second->detail);
    }
  }
  return tally.take();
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

RunOutcome Mover::carry_out(const RunPlan& run_plan) { return carry_out(run_plan.planner, run_plan.plan); }

RunOutcome Mover::carry_out(const Plan& plan, const RulesFile&) { return carry_out(*planner_, plan); }

RunOutcome Mover::carry_out(const Planner& planner, const Plan& plan) {
  RunOutcome outcome;
  // The intent record: every Move saved as planned, in one transaction, before any file is touched.
  std::vector<const Decision*> moving;
  std::vector<PlannedMove> planned;
  for (const Decision& d : plan.decisions) {
    if (std::optional<PlannedMove> intent = Planner::intent(d)) {
      moving.push_back(&d);
      planned.push_back(std::move(*intent));
    }
  }
  if (moving.empty()) return outcome;  // nothing to move: no Run, no record

  std::vector<std::int64_t> move_ids;
  const std::int64_t run_id = database_.start_run(RunKind::sort, clock_.now(), planned, move_ids);

  created_.clear();
  source_folders_ = plan.source_folders;
  try {
    for (std::size_t i = 0; i < moving.size(); ++i) {
      outcome.moves.push_back(MoveOutcome{.decision = moving[i]});
      move_one(planner, outcome.moves.back(), move_ids[i]);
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

void Mover::move_one(const Planner& planner, MoveOutcome& outcome, std::int64_t move_id) {
  const Decision& decision = *outcome.decision;
  outcome.destination = decision.destination;
  outcome.move_id = move_id;
  const auto refuse = [&](SkipReason reason, std::string detail) {
    // The reason is kept before it is saved, so it is still reported if saving it fails.
    outcome.skip = reason;
    outcome.detail = std::move(detail);
    database_.mark_failed(move_id, reason_text(reason, outcome.detail), clock_.now());
  };

  // The Planner's re-check of the Decision: the file and both folders as the Plan saw them, before every attempt.
  std::string detail;
  const auto recheck = [&](Planner::RecheckDepth depth) {
    return planner.recheck(decision, source_folders_, created_, depth, detail);
  };
  if (const auto reason = recheck(Planner::RecheckDepth::full)) return refuse(*reason, detail);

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
    if (const auto reason = recheck(Planner::RecheckDepth::quick)) return refuse(*reason, detail);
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
