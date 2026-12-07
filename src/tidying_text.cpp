#include "tidying_text.hpp"

#include <ostream>
#include <string>

#include "learned_rules.hpp"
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

namespace {

// What became of each file the undo meant to put back, then the summary line. Names and the system's words go through
// printable; paths through display_path, which escapes them itself.
void print_undo_moves(const UndoReport& report, const std::filesystem::path& home, std::ostream& out) {
  for (const UndoMoveOutcome& m : report.moves) {
    const std::string name = printable(m.from.filename().string());
    if (m.done) {
      out << "  " << display_path(m.from, home) << " -> " << display_path(m.to, home) << "\n";
      continue;
    }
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
  for (const UnsettledMove& m : report.unsettled) {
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
  const std::size_t left = report.left();
  if (report.moves.empty()) {
    out << "Nothing could be put back from Run " << report.undoing << ": "
        << (left == 1 ? "its one remaining file has" : "its remaining files have") << " an unknown outcome.\n";
    return;
  }
  out << "Put back " << count(report.moved_back(), "file", "files") << " from Run " << report.undoing;
  if (left > 0) out << "; " << count(left, "left where it is", "left where they are");
  out << ".\n";
}

}  // namespace

void print_undo(const UndoReport& report, const std::filesystem::path& home, std::ostream& out, std::ostream& err) {
  using Ended = UndoReport::Ended;
  if (report.ended == Ended::session_failed) {
    err << session_error_line(*report.session_error, home) << "\n";
    return;
  }
  print_recovery(report.recovery, home, out);
  switch (report.ended) {
    case Ended::session_failed: return;
    case Ended::not_started:
      err << "foldaway: " << printable(report.database_error) << "; nothing was moved.\n";
      return;
    case Ended::no_such_run:
      if (report.asked) {
        err << "There is no Run " << *report.asked << ". \"foldaway log\" lists the Runs that moved files.\n";
      } else {
        out << "Nothing to undo: no Run has files left to put back.\n";
      }
      return;
    case Ended::is_an_undo:
      err << "Run " << *report.asked << " is an undo; undoing an undo is not supported.\n";
      return;
    case Ended::nothing_left:
      out << "Nothing left to undo in Run " << report.undoing << ": its files are already put back.\n";
      return;
    case Ended::tried: break;
  }
  print_undo_moves(report, home, out);
  if (report.run_id && report.record_error.empty()) {
    out << "Recorded as Run " << *report.run_id << ": \"foldaway log\" shows it.\n";
  }
  for (const LearnedRule& rule : report.learned_rules_kept) {
    out << describe_learned_rule(rule, home) << " stays: undo never changes rules. "
        << "\"foldaway rules learned off " << rule.id << "\" turns it off.\n";
  }
  if (report.learned_rules_unreadable) err << "foldaway: " << printable(*report.learned_rules_unreadable) << "\n";
  if (!report.record_error.empty()) {
    err << "foldaway: stopped because the record could not be saved: " << printable(report.record_error)
        << ". The files listed above as put back did move; the rest were not touched.\n";
  }
}

}  // namespace foldaway
