#include "status_command.hpp"

#include <filesystem>
#include <optional>
#include <ostream>
#include <string>

#include "database.hpp"
#include "local_time.hpp"
#include "paths.hpp"
#include "printable.hpp"
#include "record.hpp"
#include "session.hpp"
#include "review_command.hpp"
#include "service_check.hpp"
#include "text.hpp"

namespace foldaway {
namespace {

void print_service(const std::string& launchctl, std::ostream& out) {
  switch (service_state(launchctl)) {
    case ServiceState::loaded:
      out << "Timer: loaded (the Homebrew service " << kServiceLabel << " runs foldaway every 30 minutes)\n";
      break;
    case ServiceState::not_loaded:
      out << "Timer: not loaded, so nothing is tidied unless you run \"foldaway run\". Start it with \"brew services "
             "start foldaway\".\n";
      break;
    case ServiceState::unknown:
      out << "Timer: cannot tell whether the Homebrew service " << kServiceLabel
          << " is loaded (\"brew services list\" may say).\n";
      break;
  }
}

// Worked out from the disk each time, not from the record: before setup a timer Run saves nothing, and the file may
// have gone since the last Run. Left out when the last error already says so, so it is said once.
void print_rules_file(const StatusFacts& status, const std::filesystem::path& home, std::ostream& out) {
  const std::filesystem::path path = rules_file_path(home);
  std::error_code error;
  if (std::filesystem::symlink_status(path, error).type() != std::filesystem::file_type::not_found) return;
  if (status.last_error) {
    for (const std::string& line : status.last_error->lines) {
      if (line.starts_with("No rules file yet at ")) return;
    }
  }
  out << "Rules: no rules file yet at " << display_path(path, home)
      << ", so nothing is tidied. Run \"foldaway start\" to set up.\n";
}

void print_last_run(const StatusFacts& status, const std::filesystem::path& home, std::ostream& out) {
  if (!status.last_run) {
    out << "Last Run: none yet (no Run has moved a file)\n";
    return;
  }
  const StatusFacts::LastRun& run = *status.last_run;
  out << "Last Run: Run " << run.id << ", " << word(run.kind) << ", " << local_time(run.started_at) << ", moved "
      << count(static_cast<std::size_t>(run.moved), "file", "files");
  if (run.undone > 0) out << " (" << run.undone << " since put back by undo)";
  if (run.state == RunState::interrupted) {
    out << " (interrupted)";
  } else if (run.state == RunState::running) {
    out << " (not finished: still going, or stopped part way)";
  }
  out << "\n";
  // Only the Moves the system refused: other failed Moves were refused by the last check (the file changed, is no
  // longer idle, or the Run was interrupted) and are tried again by the next Run, so they are not a problem to see.
  if (run.failed_moves.empty()) return;
  out << "  " << count(run.failed_moves.size(), "file", "files") << " failed to move:\n";
  for (const MoveRecord& m : run.failed_moves) {
    out << "    " << display_path(m.original, home) << ": " << printable(m.reason) << "\n";
  }
}

void print_last_error(const StatusFacts& status, std::ostream& out) {
  if (!status.last_error) {
    out << "Last error: none\n";
    return;
  }
  // Stored as it was; escaped here, once, line by line.
  out << "Last error, " << local_time(status.last_error->at) << ":\n";
  for (const std::string& line : status.last_error->lines) out << "  " << printable(line) << "\n";
}

void print_needs_review(const StatusFacts& status, const std::filesystem::path& home, std::ostream& out) {
  if (status.needs_review.empty()) {
    out << "Needs review: none\n";
    return;
  }
  out << "Needs review: " << count(status.needs_review.size(), "Move", "Moves")
      << " whose outcome is unknown; the file may be at either path\n";
  for (const MoveRecord& m : status.needs_review) {
    out << "  " << display_path(m.original, home) << " -> " << display_path(m.destination, home) << ": "
        << printable(m.reason) << "; " << review_resolve_hint(m.id) << "\n";
  }
}

}  // namespace

int status_command(const std::filesystem::path& home, const std::string& launchctl, std::ostream& out,
                   std::ostream& err) {
  StatusFacts status;
  try {
    const std::optional<UnlockedSession> session = UnlockedSession::open(home);
    if (session) status = session->record().status();
  } catch (const SessionError& e) {
    err << "foldaway: " << printable(e.what()) << "\n";
    return 1;
  } catch (const DatabaseError& e) {
    err << "foldaway: " << printable(e.what()) << "\n";
    return 1;
  }
  print_service(launchctl, out);
  print_rules_file(status, home, out);
  print_last_run(status, home, out);
  print_last_error(status, out);
  print_needs_review(status, home, out);
  // Only when setup's Backlog question was answered No: files that were idle then are never moved.
  if (status.backlog_cutoff) {
    out << "Backlog: left alone for good since " << local_time(*status.backlog_cutoff)
        << "; \"foldaway run --backlog\" asks again\n";
  }
  return 0;
}

}  // namespace foldaway
