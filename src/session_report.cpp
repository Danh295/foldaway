#include "session_report.hpp"

#include <cstdint>
#include <ostream>
#include <set>

#include "paths.hpp"
#include "printable.hpp"
#include "review_command.hpp"

namespace foldaway {

std::string session_error_line(const SessionError& error, const std::filesystem::path& home) {
  switch (error.kind()) {
    case SessionError::Kind::cannot_make_folder:
      return "Cannot make the folder " + display_path(data_folder(home), home) + ": " + error.what();
    case SessionError::Kind::cannot_open_lock: return printable(error.what());
    case SessionError::Kind::lock_held:
      return "Another foldaway command is changing files right now. Try again when it has finished.";
    case SessionError::Kind::cannot_open_database: return "foldaway: " + printable(error.what());
    case SessionError::Kind::cannot_save_recovery:
      return "foldaway: a Run that stopped part way could not be settled: " + printable(error.what()) +
             ". Nothing was moved.";
  }
  return printable(error.what());
}

void print_recovery(const RecoveryOutcome& outcome, const std::filesystem::path& home, std::ostream& out) {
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
}

}  // namespace foldaway
