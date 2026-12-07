#include "looking_text.hpp"

#include <ostream>
#include <string>

#include "local_time.hpp"
#include "paths.hpp"
#include "printable.hpp"
#include "receipt.hpp"
#include "review_command.hpp"
#include "service_check.hpp"
#include "text.hpp"

namespace foldaway {
namespace {

void print_timer(ServiceState timer, std::ostream& out) {
  switch (timer) {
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

void print_status(const StatusReport& report, const std::filesystem::path& home, std::ostream& out) {
  print_timer(report.timer, out);
  if (report.no_rules_file) {
    out << "Rules: no rules file yet at " << display_path(*report.no_rules_file, home)
        << ", so nothing is tidied. Run \"foldaway start\" to set up.\n";
  }
  print_last_run(report.record, home, out);
  print_last_error(report.record, out);
  print_needs_review(report.record, home, out);
  // Only when setup's Backlog question was answered No: files that were idle then are never moved.
  if (report.record.backlog_cutoff) {
    out << "Backlog: left alone for good since " << local_time(*report.record.backlog_cutoff)
        << "; \"foldaway run --backlog\" asks again\n";
  }
}

void print_log(const LogReport& report, const std::filesystem::path& home, bool full, std::ostream& out) {
  if (report.receipts.empty()) {
    out << "No Receipts yet: no Run has moved a file.\n";
    return;
  }
  for (std::size_t i = 0; i < report.receipts.size(); ++i) {
    if (i > 0) out << "\n";
    print_receipt(report.receipts[i], home, full, out);
  }
}

void print_learned_rules(const LearnedRulesReport& report, const std::filesystem::path& home, std::ostream& out) {
  if (report.rules.empty()) {
    out << "No Learned rules yet. \"foldaway fix <file>\" can add one.\n";
    return;
  }
  for (const LearnedRule& rule : report.rules) {
    out << rule.id << "  " << (rule.enabled ? "on " : "off") << "  ." << printable(rule.extension) << " -> "
        << display_path(rule.destination, home) << "  (added by Run " << rule.created_by_run << ")\n";
  }
  out << "Learned rules come after the Rules in your rules file and use its top-level idle_hours. Turn one off "
         "with \"foldaway rules learned off <id>\".\n";
}

}  // namespace foldaway
