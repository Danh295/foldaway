#include "tidying_text.hpp"

#include <ostream>
#include <string>

#include "looking_text.hpp"
#include "paths.hpp"
#include "printable.hpp"
#include "review_hint.hpp"
#include "rules.hpp"
#include "session_report.hpp"
#include "text.hpp"

namespace foldaway {
namespace {

// One item left alone, with its reason and any Rule: looking_text.hpp's print_left_alone, for a RunItem.
void print_left_alone(const RunItem& item, std::ostream& out) {
  out << "  " << printable(item.source.filename().string()) << ": left alone, " << describe(*item.skip);
  if (!item.detail.empty()) out << " (" << printable(item.detail) << ")";
  if (!item.rule_name.empty()) out << " (Rule \"" << printable(item.rule_name) << "\")";
  out << "\n";
}

// Every item in Plan order, under its Source folder, then the summary line.
void print_items(const RunReport& report, const std::filesystem::path& home, std::ostream& out) {
  const std::filesystem::path* heading = nullptr;
  for (const RunItem& item : report.items) {
    if (!heading || *heading != item.source_folder) {
      heading = &item.source_folder;
      out << "Source folder " << display_path(item.source_folder, home) << "\n";
    }
    const std::string name = printable(item.source.filename().string());
    switch (item.result) {
      case RunItem::Result::moved:
        out << "  " << name << " -> " << display_path(item.destination, home) << " (Rule \""
            << printable(item.rule_name) << "\")\n";
        break;
      case RunItem::Result::needs_review:
        out << "  " << name << ": needs review, " << printable(item.detail) << "; it may now be at "
            << display_path(item.destination, home) << " (Rule \"" << printable(item.rule_name) << "\"); "
            << review_resolve_hint(item.move_id) << "\n";
        break;
      case RunItem::Result::left_alone:
        print_left_alone(item, out);
        break;
      case RunItem::Result::not_tried:
        out << "  " << name << ": left alone, not tried (the Run stopped first)";
        if (!item.rule_name.empty()) out << " (Rule \"" << printable(item.rule_name) << "\")";
        out << "\n";
        break;
    }
  }
  const std::size_t moved = report.moved();
  const std::size_t review = report.needing_review();
  const std::size_t left = report.items.size() - moved - review;
  out << (moved == 0 ? std::string("Nothing moved") : "Moved " + count(moved, "file", "files"));
  if (review > 0) out << "; " << count(review, "file needs", "files need") << " review";
  if (left > 0) out << "; " << count(left, "item", "items") << " left alone";
  out << ".\n";
  // After a Run that moved files and finished its record (which saved its Receipt), how to see and undo it.
  if (report.run_id && moved > 0 && report.record_error.empty()) {
    out << "Receipt saved: \"foldaway log\" shows it; \"foldaway undo --run " << *report.run_id
        << "\" puts these files back.\n";
  }
}

void print_notices(const RunReport& report, const std::filesystem::path& home, std::ostream& err) {
  for (const RulesNotice& notice : report.notices) {
    // A Run's rules are never made or replaced by defaults, so the only notice is a Source folder left out.
    if (notice.kind == RulesNotice::Kind::data_folder_left_out) {
      err << "Source folder " << display_path(notice.path, home)
          << " is foldaway's own data folder, so it is never tidied.\n";
    }
  }
}

// The whole report, or all but Recovery's outcome when recovery_shown.
void print_run_report(const RunReport& report, const std::filesystem::path& home, bool recovery_shown,
                      std::ostream& out, std::ostream& err) {
  using Ended = RunReport::Ended;
  if (report.ended == Ended::before_setup) {
    // For the service's log; `status` works the reason out from the disk.
    err << printable(no_rules_file_text(rules_file_path(home))) << "\n";
    return;
  }
  print_notices(report, home, err);
  for (const std::string& line : report.rules_problems) err << printable(line) << "\n";
  if (report.session_error) err << session_error_line(*report.session_error, home) << "\n";
  if (!recovery_shown) print_recovery(report.recovery, home, out);
  if (report.ended == Ended::record_unreadable || report.ended == Ended::intent_not_saved ||
      report.ended == Ended::question_failed) {
    err << "foldaway: " << printable(report.database_error) << "; nothing was moved.\n";
  }
  if (report.last_error_not_saved) {
    err << "foldaway: could not save the last error: " << printable(*report.last_error_not_saved) << "\n";
  }
  if (report.ended == Ended::carried_out) print_items(report, home, out);
  print_source_problems(report.source_problems, home, err);
  if (!report.record_error.empty()) {
    err << "foldaway: stopped because the record could not be saved: " << printable(report.record_error)
        << ". The files listed above as moved did move; the rest were not touched.\n";
  }
}

}  // namespace

void print_run(const RunReport& report, const std::filesystem::path& home, std::ostream& out, std::ostream& err) {
  print_run_report(report, home, false, out, err);
}

void print_run_after_question(const RunReport& report, const std::filesystem::path& home, std::ostream& out,
                              std::ostream& err) {
  print_run_report(report, home, true, out, err);
}

}  // namespace foldaway
