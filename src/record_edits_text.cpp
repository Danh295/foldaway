#include "record_edits_text.hpp"

#include <ostream>

#include "learned_rules_text.hpp"
#include "paths.hpp"
#include "printable.hpp"

namespace foldaway {

void print_review_resolve(const ReviewResolveReport& report, const std::filesystem::path& home, std::ostream& out,
                          std::ostream& err) {
  const std::int64_t move_id = report.move_id;
  const ReviewMove& move = report.move;
  switch (report.outcome) {
    case ReviewResolveReport::Outcome::no_such_move:
      err << "There is no Move " << move_id << ". \"foldaway log\" lists the Moves that need review.\n";
      return;
    case ReviewResolveReport::Outcome::does_not_need_review:
      err << "Move " << move_id << " does not need review (it is " << word(move.state);
      if (move.state == MoveState::planned) {
        err << ": its Run stopped part way and has not been settled yet; the next \"foldaway run\" or \"foldaway "
               "undo\" settles it";
      }
      err << ").\n";
      return;
    case ReviewResolveReport::Outcome::already_resolved:
      out << "Move " << move_id << " is already resolved.\n";
      return;
    case ReviewResolveReport::Outcome::resolved:
      break;
  }
  out << "Move " << move_id << " (" << printable(move.original.filename().string())
      << ") is marked resolved. No file was touched.\n";
  switch (report.undo) {
    case ReviewResolveReport::Undo::putting_back_undoable_again:
      out << "The move it was putting back (Run " << *move.reversed_run << ") is undoable again: \"foldaway "
          << "undo --run " << *move.reversed_run << "\" puts the file back if it is still at "
          << display_path(move.original, home) << ", unchanged. If the file is already back, the record still "
          << "lists it as moved by Run " << *move.reversed_run << ", and undo says it is no longer where it was "
          << "moved.\n";
      break;
    case ReviewResolveReport::Undo::putting_back_unchanged:
      out << "The move it was putting back (Run " << *move.reversed_run << ") is " << word(*move.reversed_state)
          << ", so undo is not changed by this.\n";
      break;
    case ReviewResolveReport::Undo::never_recorded_as_done:
      out << "It is not undoable: the move was never recorded as done, so undo leaves it alone. Runs no longer "
          << "leave alone a file at " << display_path(move.original, home) << " or "
          << display_path(move.destination, home) << " because of it.\n";
      break;
  }
}

void print_learned_switch(const LearnedSwitchReport& report, const std::filesystem::path& home, std::ostream& out,
                          std::ostream& err) {
  if (!report.switched) {
    err << "There is no Learned rule " << report.id << ". \"foldaway rules learned\" lists them.\n";
    return;
  }
  const LearnedRuleSwitched& switched = *report.switched;
  out << describe_learned_rule(switched.rule, home) << " is now " << (switched.rule.enabled ? "on" : "off") << ".\n";
  print_switched_off(switched.switched_off, home, out);
}

}  // namespace foldaway
