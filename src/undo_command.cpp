#include "undo_command.hpp"

#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <utility>
#include <variant>

#include "clock.hpp"
#include "database.hpp"
#include "filesystem.hpp"
#include "learned_rules.hpp"
#include "mover.hpp"
#include "paths.hpp"
#include "planner.hpp"
#include "printable.hpp"
#include "review_command.hpp"
#include "session.hpp"
#include "session_report.hpp"
#include "text.hpp"

namespace foldaway {
namespace {

constexpr const char* kNothingToUndo = "Nothing to undo: no Run has files left to put back.\n";

// Prints what became of each file and the summary. Returns how many were left where they are. Names and the
// system's words go through printable; paths through display_path, which escapes them itself.
std::size_t report(const UndoOutcome& outcome, const std::filesystem::path& home, std::ostream& out) {
  std::size_t left = 0;
  for (const UndoMoveOutcome& m : outcome.moves) {
    const std::string name = printable(m.from.filename().string());
    if (m.done) {
      out << "  " << display_path(m.from, home) << " -> " << display_path(m.to, home) << "\n";
      continue;
    }
    ++left;
    if (m.needs_review) {
      out << "  " << name << ": needs review, " << printable(m.detail) << "; it may now be at "
          << display_path(m.to, home) << " or still at " << display_path(m.from, home) << "; "
          << review_resolve_hint(m.move_id) << "\n";
      continue;
    }
    out << "  " << name << ": left where it is, " << describe(*m.skip);
    if (m.skip == UndoSkip::original_taken) {
      out << " (" << display_path(m.to, home) << ")";
    } else if (m.skip == UndoSkip::original_folder_gone) {
      out << " (" << display_path(m.to.parent_path(), home) << ")";
    } else if (!m.detail.empty()) {
      out << " (" << printable(m.detail) << ")";
    }
    out << "\n";
  }
  for (const UnsettledMove& m : outcome.unsettled) {
    ++left;
    out << "  " << printable(m.original.filename().string()) << ": left alone, ";
    switch (m.why) {
      case UnsettledMove::Why::never_finished: out << "its move was never recorded as finished"; break;
      case UnsettledMove::Why::needs_review:
        out << "its move needs review (" << review_resolve_hint(m.id) << ")";
        break;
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
  out << "Put back " << count(outcome.moved_back(), "file", "files") << " from Run " << outcome.undoing;
  if (left > 0) out << "; " << count(left, "left where it is", "left where they are");
  out << ".\n";
  return left;
}

}  // namespace

int undo_command(const std::filesystem::path& home, std::optional<std::int64_t> run, Filesystem& filesystem,
                 std::ostream& out, std::ostream& err) {
  const auto no_such_run = [&] {
    err << "There is no Run " << *run << ". \"foldaway log\" lists the Runs that moved files.\n";
    return 1;
  };
  const auto nothing_to_undo = [&] {
    if (run) return no_such_run();
    out << kNothingToUndo;
    return 0;
  };
  // With no database there is no Run: nothing is made, not even the data folder (where the lock file lives).
  SystemClock clock;
  std::optional<LockedSession> session;
  try {
    // A Run that stopped part way is settled first, so a file it did move can be put back.
    auto opened = LockedSession::open(home, LockedSession::IfNoRecord::open_only_if_exists,
                                      LockedSession::WhenHeld::refuse, filesystem, clock);
    if (std::holds_alternative<LockedSession::NotOpened>(opened)) return nothing_to_undo();
    session.emplace(std::move(std::get<LockedSession>(opened)));
  } catch (const SessionError& e) {
    err << session_error_line(e, home) << "\n";
    return 1;
  }
  print_recovery(session->recovery(), home, out);
  Database* const database = &session->database();
  const bool recovered_needs_review = session->recovery().any_needs_review();
  // From here on, a Move recovery flagged as needing review makes the exit status 1, as one of undo's own would.
  const auto status_after_recovery = [&](int s) { return recovered_needs_review ? 1 : s; };
  UndoOutcome outcome;
  try {
    std::int64_t target = 0;
    if (run) {
      const std::optional<RunKind> kind = session->record().run_kind(*run);
      if (!kind) return no_such_run();
      if (*kind == RunKind::undo) {
        err << "Run " << *run << " is an undo; undoing an undo is not supported.\n";
        return 1;
      }
      target = *run;
    } else {
      const std::optional<std::int64_t> latest = session->record().latest_undoable_run();
      if (!latest) return status_after_recovery(nothing_to_undo());
      target = *latest;
    }
    const Planner planner(filesystem, clock);
    outcome = Mover(filesystem, clock, planner, *database).undo(target);
  } catch (const DatabaseError& e) {
    // Only reading the record or saving the intent record can fail this way, before any file is touched.
    err << "foldaway: " << printable(e.what()) << "; nothing was moved.\n";
    return 1;
  }

  if (outcome.moves.empty() && outcome.unsettled.empty()) {
    out << "Nothing left to undo in Run " << outcome.undoing << ": its files are already put back.\n";
    return status_after_recovery(0);
  }
  const std::size_t left = report(outcome, home, out);
  if (outcome.run_id && outcome.database_error.empty()) {
    out << "Recorded as Run " << *outcome.run_id << ": \"foldaway log\" shows it.\n";
  }
  // Undo reverses file moves, never rules: a Learned rule the undone fix Run added stays, and this says so.
  print_learned_rules_kept(session->record(), outcome.undoing, home, out, err);
  if (!outcome.database_error.empty()) {
    err << "foldaway: stopped because the record could not be saved: " << printable(outcome.database_error)
        << ". The files listed above as put back did move; the rest were not touched.\n";
  }
  return status_after_recovery(left > 0 || !outcome.database_error.empty() ? 1 : 0);
}

}  // namespace foldaway
