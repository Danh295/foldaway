#include "undo_command.hpp"

#include <memory>
#include <ostream>
#include <string>
#include <system_error>

#include "clock.hpp"
#include "database.hpp"
#include "filesystem.hpp"
#include "lock.hpp"
#include "mover.hpp"
#include "paths.hpp"
#include "planner.hpp"

namespace foldaway {
namespace {

std::string files(std::size_t n) { return std::to_string(n) + (n == 1 ? " file" : " files"); }

constexpr const char* kNothingToUndo = "Nothing to undo: no Run has files left to put back.\n";

// Prints what became of each file and the summary. Returns how many were left where they are.
std::size_t report(const UndoOutcome& outcome, const std::filesystem::path& home, std::ostream& out) {
  std::size_t left = 0;
  for (const UndoMoveOutcome& m : outcome.moves) {
    const std::string name = m.from.filename().string();
    if (m.done) {
      out << "  " << display_path(m.from, home) << " -> " << display_path(m.to, home) << "\n";
      continue;
    }
    ++left;
    if (m.needs_review) {
      out << "  " << name << ": needs review, " << m.detail << "; it may now be at " << display_path(m.to, home)
          << " or still at " << display_path(m.from, home) << "\n";
      continue;
    }
    out << "  " << name << ": left where it is, " << describe(*m.skip);
    if (m.skip == UndoSkip::original_taken) {
      out << " (" << display_path(m.to, home) << ")";
    } else if (m.skip == UndoSkip::original_folder_gone) {
      out << " (" << display_path(m.to.parent_path(), home) << ")";
    } else if (!m.detail.empty()) {
      out << " (" << m.detail << ")";
    }
    out << "\n";
  }
  for (const UnsettledMove& m : outcome.unsettled) {
    ++left;
    out << "  " << m.original.filename().string() << ": left alone, ";
    switch (m.why) {
      case UnsettledMove::Why::never_finished: out << "its move was never recorded as finished"; break;
      case UnsettledMove::Why::needs_review: out << "its move needs review (the system gave an unexpected error)"; break;
      case UnsettledMove::Why::undo_unsettled: out << "an earlier undo of it stopped or needs review"; break;
    }
    out << "; it may be at " << display_path(m.original, home) << " or " << display_path(m.destination, home)
        << "\n";
  }
  if (outcome.moves.empty()) {
    out << "Nothing could be put back from Run " << outcome.undoing << ": "
        << (left == 1 ? "its one remaining file has" : "its remaining files have") << " an unknown outcome.\n";
    return left;
  }
  out << "Put back " << files(outcome.moved_back()) << " from Run " << outcome.undoing;
  if (left > 0) out << "; " << left << (left == 1 ? " left where it is" : " left where they are");
  out << ".\n";
  return left;
}

}  // namespace

int undo_command(const std::filesystem::path& home, std::optional<std::int64_t> run, std::ostream& out,
                 std::ostream& err) {
  const auto no_such_run = [&] {
    err << "There is no Run " << *run << ". \"foldaway log\" lists the Runs that moved files.\n";
    return 1;
  };
  // With no database there is no Run: nothing is made, not even the data folder.
  std::error_code error;
  if (!std::filesystem::exists(database_file_path(home), error)) {
    if (run) return no_such_run();
    out << kNothingToUndo;
    return 0;
  }

  std::optional<Lock> lock;
  try {
    lock = Lock::try_take(lock_file_path(home));
  } catch (const std::system_error& e) {
    err << e.what() << "\n";
    return 1;
  }
  if (!lock) {
    err << "Another foldaway command is changing files right now. Try again when it has finished.\n";
    return 1;
  }

  RealFilesystem filesystem;
  SystemClock clock;
  UndoOutcome outcome;
  try {
    std::unique_ptr<Database> database = Database::open_existing(database_file_path(home));
    if (!database) {
      if (run) return no_such_run();
      out << kNothingToUndo;
      return 0;
    }
    std::int64_t target = 0;
    if (run) {
      const std::optional<std::string> kind = database->run_kind(*run);
      if (!kind) return no_such_run();
      if (*kind == "undo") {
        err << "Run " << *run << " is an undo; undoing an undo is not supported.\n";
        return 1;
      }
      target = *run;
    } else {
      const std::optional<std::int64_t> latest = database->latest_undoable_run();
      if (!latest) {
        out << kNothingToUndo;
        return 0;
      }
      target = *latest;
    }
    const Planner planner(filesystem, clock);
    outcome = Mover(filesystem, clock, planner, *database).undo(target);
  } catch (const DatabaseError& e) {
    // Only reading the record or saving the intent record can fail this way, before any file is touched.
    err << "foldaway: " << e.what() << "; nothing was moved.\n";
    return 1;
  }

  if (outcome.moves.empty() && outcome.unsettled.empty()) {
    out << "Nothing left to undo in Run " << outcome.undoing << ": its files are already put back.\n";
    return 0;
  }
  const std::size_t left = report(outcome, home, out);
  if (outcome.run_id && outcome.database_error.empty()) {
    out << "Recorded as Run " << *outcome.run_id << ": \"foldaway log\" shows it.\n";
  }
  if (!outcome.database_error.empty()) {
    err << "foldaway: stopped because the record could not be saved: " << outcome.database_error
        << ". The files listed above as put back did move; the rest were not touched.\n";
  }
  return left > 0 || !outcome.database_error.empty() ? 1 : 0;
}

}  // namespace foldaway
