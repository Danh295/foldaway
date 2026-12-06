#include "command_setup.hpp"

#include "review_command.hpp"

namespace foldaway {

void hold_files_needing_review(Database& database, Planner& planner) {
  for (const ReviewHold& hold : database.paths_needing_review()) {
    planner.hold_for_review(hold.path, review_resolve_hint(hold.move_id));
  }
}

}  // namespace foldaway
