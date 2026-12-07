#include "record_edits.hpp"

#include <optional>
#include <utility>

#include "database.hpp"
#include "session.hpp"

namespace foldaway::record_edits {
namespace {

// Opens an unlocked Session and makes one edit through its Record, or gives back the report for "nothing to edit" when
// there is no Record yet. Turns both ways the Record can fail (opening; a read or save after opening) into
// RecordUnreadable, with the same raw words.
template <typename Report, typename Edit>
Report edit_record(const std::filesystem::path& home, Report nothing_to_edit, Edit edit) {
  try {
    std::optional<UnlockedSession> session = UnlockedSession::open(home);
    if (!session) return nothing_to_edit;
    UnlockedRecord record = session->record();
    return edit(record, std::move(nothing_to_edit));
  } catch (const SessionError& e) {
    throw RecordUnreadable(e.what());
  } catch (const DatabaseError& e) {
    throw RecordUnreadable(e.what());
  }
}

}  // namespace

ReviewResolveReport review_resolve(const std::filesystem::path& home, std::int64_t move_id, const Clock& clock) {
  ReviewResolveReport report;
  report.move_id = move_id;
  return edit_record(home, std::move(report), [&](UnlockedRecord& record, ReviewResolveReport report) {
    const std::optional<ReviewMove> move = record.move_for_review(move_id);
    if (!move) return report;
    report.move = *move;
    if (move->state != MoveState::needs_review) {
      report.outcome = ReviewResolveReport::Outcome::does_not_need_review;
      return report;
    }
    if (move->resolved) {
      report.outcome = ReviewResolveReport::Outcome::already_resolved;
      return report;
    }
    record.resolve_review(move_id, clock.now());
    report.outcome = ReviewResolveReport::Outcome::resolved;
    if (!move->reversed_run) {
      report.undo = ReviewResolveReport::Undo::never_recorded_as_done;
    } else if (move->reversed_state == MoveState::done) {
      report.undo = ReviewResolveReport::Undo::putting_back_undoable_again;
    } else {
      report.undo = ReviewResolveReport::Undo::putting_back_unchanged;
    }
    return report;
  });
}

LearnedSwitchReport switch_learned_rule(const std::filesystem::path& home, LearnedSwitch change) {
  return edit_record(home, LearnedSwitchReport{change.id, std::nullopt},
                     [&](UnlockedRecord& record, LearnedSwitchReport report) {
                       report.switched = record.switch_learned_rule(change.id, change.on);
                       return report;
                     });
}

}  // namespace foldaway::record_edits
