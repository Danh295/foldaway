#include "command_setup.hpp"

#include <ostream>
#include <set>
#include <system_error>

#include "clock.hpp"
#include "mover.hpp"
#include "paths.hpp"
#include "planner.hpp"
#include "printable.hpp"
#include "review_command.hpp"

namespace foldaway {

std::optional<Lock> take_command_lock(const std::filesystem::path& home, bool quiet_when_held, std::ostream& err,
                                      int& status) {
  std::optional<Lock> lock;
  try {
    lock = Lock::try_take(lock_file_path(home));
  } catch (const std::system_error& e) {
    err << printable(e.what()) << "\n";
    status = 1;
    return std::nullopt;
  }
  if (!lock) {
    status = quiet_when_held ? 0 : 1;
    if (!quiet_when_held) {
      err << "Another foldaway command is changing files right now. Try again when it has finished.\n";
    }
  }
  return lock;
}

bool open_command_database(const std::filesystem::path& home, IfNoDatabase if_missing,
                           std::unique_ptr<Database>& database, std::ostream& err) {
  try {
    if (if_missing == IfNoDatabase::create) {
      database = std::make_unique<Database>(database_file_path(home));
    } else {
      database = Database::open_existing(database_file_path(home));
    }
  } catch (const DatabaseError& e) {
    err << "foldaway: " << printable(e.what()) << "\n";
    return false;
  }
  return true;
}

bool recover_first(Filesystem& filesystem, Database& database, const std::filesystem::path& home, std::ostream& out,
                   std::ostream& err, bool& needs_review) {
  SystemClock clock;
  const Planner planner(filesystem, clock);
  RecoveryOutcome outcome;
  try {
    outcome = Mover(filesystem, clock, planner, database).recover();
  } catch (const DatabaseError& e) {
    err << "foldaway: a Run that stopped part way could not be settled: " << printable(e.what())
        << ". Nothing was moved.\n";
    return false;
  }
  needs_review = outcome.any_needs_review();
  // Each stopped Run once, oldest first, with what was found for each of its Moves still planned.
  std::set<std::int64_t> runs(outcome.runs_interrupted.begin(), outcome.runs_interrupted.end());
  for (const RecoveredMove& m : outcome.moves) runs.insert(m.run_id);
  for (const std::int64_t run : runs) {
    out << "Run " << run << " stopped part way; settled it now:\n";
    bool any = false;
    for (const RecoveredMove& m : outcome.moves) {
      if (m.run_id != run) continue;
      any = true;
      const std::string name = printable(m.original.filename().string());
      switch (m.found) {
        case RecoveredMove::Found::moved:
          out << "  " << name << ": found moved to " << display_path(m.destination, home) << "\n";
          break;
        case RecoveredMove::Found::not_moved:
          out << "  " << name << ": found not moved, still at " << display_path(m.original, home) << "\n";
          break;
        case RecoveredMove::Found::needs_review:
          out << "  " << name << ": needs review, " << printable(m.detail) << "; it may be at "
              << display_path(m.original, home) << " or " << display_path(m.destination, home) << "; "
              << review_resolve_hint(m.move_id) << "\n";
          break;
      }
    }
    if (!any) out << "  nothing was left to settle; every file it got to was already recorded\n";
  }
  return true;
}

void hold_files_needing_review(Database& database, Planner& planner) {
  for (const ReviewHold& hold : database.paths_needing_review()) {
    planner.hold_for_review(hold.path, review_resolve_hint(hold.move_id));
  }
}

}  // namespace foldaway
