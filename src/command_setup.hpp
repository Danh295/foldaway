#pragma once

#include "database.hpp"
#include "planner.hpp"

namespace foldaway {

// The one command-setup helper left (the Lock, opening the database and Recovery moved to the locked Session,
// session.hpp). Ticket 23 deletes it, when the Planner takes its holds from the Session.

// Tells the Planner every path of a needs-review Move not yet resolved, so a file there is left alone as "needs
// review" until a person resolves it. Called after recovery, so a Move it just flagged is held in the same Run.
// Throws DatabaseError if the record cannot be read.
void hold_files_needing_review(Database& database, Planner& planner);

}  // namespace foldaway
