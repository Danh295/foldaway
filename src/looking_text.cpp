#include "looking_text.hpp"

#include <ostream>
#include <string>

#include "local_time.hpp"
#include "paths.hpp"
#include "printable.hpp"
#include "receipt.hpp"
#include "review_command.hpp"
#include "run_safety.hpp"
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

void print_left_alone(const Decision& d, SkipReason reason, const std::string& detail, std::ostream& out) {
  out << "  " << printable(d.source.filename().string()) << ": left alone, " << describe(reason);
  if (!detail.empty()) out << " (" << printable(detail) << ")";
  if (!d.rule_name.empty()) out << " (Rule \"" << printable(d.rule_name) << "\")";
  out << "\n";
}

void print_source_problems(const std::vector<SourceProblem>& problems, const std::filesystem::path& home,
                           std::ostream& err) {
  for (const SourceProblem& p : problems) err << source_problem_message(p, home) << "\n";
}

void print_dry_run(const DryRunReport& report, const std::filesystem::path& home, std::ostream& out,
                   std::ostream& err) {
  if (report.warning) err << "foldaway: " << printable(*report.warning) << "\n";
  const Plan& plan = report.plan;
  out << "Dry run: nothing is moved and nothing is recorded.\n";
  std::size_t moving = 0;
  // Every Source folder that was read gets its heading, an empty one too, so an empty folder is told apart from one
  // that could not be read (which is reported after, and has no heading).
  std::size_t next = 0;
  for (const std::filesystem::path& folder : plan.folders_read) {
    out << "Source folder " << display_path(folder, home) << "\n";
    if (next == plan.decisions.size() || plan.decisions[next].source_folder != folder) out << "  (empty)\n";
    for (; next < plan.decisions.size() && plan.decisions[next].source_folder == folder; ++next) {
      const Decision& d = plan.decisions[next];
      if (d.moves()) {
        ++moving;
        out << "  " << printable(d.source.filename().string()) << " -> " << display_path(d.destination, home)
            << " (Rule \"" << printable(d.rule_name) << "\")\n";
      } else {
        print_left_alone(d, *d.skip, d.detail, out);
      }
    }
  }
  out << count(moving, "file", "files") << " would move; "
      << count(plan.decisions.size() - moving, "item", "items") << " left alone.\n";
  print_source_problems(plan.problems, home, err);
}

void print_unsorted(const UnsortedReport& report, const std::filesystem::path& home, std::ostream& out,
                    std::ostream& err) {
  if (report.learned_rules_unreadable) {
    err << "foldaway: " << printable(*report.learned_rules_unreadable) << "; the list leaves out any Learned rules.\n";
  }
  for (const std::filesystem::path& file : report.files) out << display_path(file, home) << "\n";
  out << "No Rule matches " << count(report.files.size(), "file", "files") << ".\n";
  print_source_problems(report.problems, home, err);
}

}  // namespace foldaway
