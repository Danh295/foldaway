#include "tidying_fix_text.hpp"

#include <ostream>

#include "learned_rules_text.hpp"
#include "looking_text.hpp"
#include "paths.hpp"
#include "printable.hpp"
#include "review_hint.hpp"
#include "rule_engine.hpp"
#include "session_report.hpp"

namespace foldaway {

namespace {

void print_held(const std::filesystem::path& path, std::int64_t move, const std::filesystem::path& home,
                std::ostream& err) {
  err << display_path(path, home) << " is held by a Move that needs review, so \"foldaway fix\" leaves it alone; "
      << review_resolve_hint(move) << ".\n";
}

void print_cannot_go_there(const std::filesystem::path& folder, SkipReason problem, const std::string& detail,
                           const std::filesystem::path& home, std::ostream& err) {
  std::string text =
      problem == SkipReason::already_in_destination ? "it is already in that folder" : describe(problem);
  if (!detail.empty()) text += " (" + detail + ")";
  err << "Cannot move it to " << display_path(folder, home) << ": " << printable(text) << ". Nothing was moved.\n";
}

void print_nothing_moved(const std::string& database_error, std::ostream& err) {
  err << "foldaway: " << printable(database_error) << "; nothing was moved.\n";
}

void print_already_sends(const LearnedRule& rule, const std::string& extension, const std::filesystem::path& home,
                         std::ostream& out) {
  out << describe_learned_rule(rule, home) << " already sends ." << printable(extension) << " files there.\n";
}

}  // namespace

void print_fix_look(const FixLook& look, const std::filesystem::path& home, std::ostream& out, std::ostream& err) {
  print_recovery(look.recovery, home, out);
  const std::string name = look.path.filename().string();
  switch (look.ended) {
    case FixLook::Ended::no_file:
      err << "There is no file at " << display_path(look.path, home) << ". \"foldaway fix\" takes one file.\n";
      break;
    case FixLook::Ended::not_a_file:
      err << display_path(look.path, home) << " is not a plain file. \"foldaway fix\" takes one file.\n";
      break;
    case FixLook::Ended::no_match:
      err << "There is no file named " << printable(name)
          << " here, in a Source folder or where foldaway moved one. \"foldaway fix\" takes one file.\n";
      break;
    case FixLook::Ended::several_matches:
      print_source_problems(look.source_problems, home, err);
      err << "More than one file is or was named " << printable(name) << ":\n";
      for (const std::filesystem::path& match : look.matches) err << "  " << display_path(match, home) << "\n";
      err << "Nothing was moved. Run \"foldaway fix\" again with the full path of the one you mean.\n";
      break;
    case FixLook::Ended::source_unread:
      print_source_problems(look.source_problems, home, err);
      err << "So foldaway cannot tell which file " << printable(name) << " is.";
      if (!look.matches.empty()) err << " It found only this one:";
      err << "\n";
      for (const std::filesystem::path& match : look.matches) err << "  " << display_path(match, home) << "\n";
      err << "Nothing was moved. Run \"foldaway fix\" again with the full path of the file you mean.\n";
      break;
    case FixLook::Ended::session_failed:
      err << session_error_line(*look.session_error, home) << "\n";
      break;
    case FixLook::Ended::record_unreadable:
      print_nothing_moved(look.database_error, err);
      break;
    case FixLook::Ended::held_for_review:
      print_held(look.path, look.held_by, home, err);
      break;
    case FixLook::Ended::elsewhere:
      err << "foldaway did not move " << display_path(look.path, home)
          << ", and it is not in a Source folder, so \"foldaway fix\" leaves it alone. Move it yourself.\n";
      break;
    case FixLook::Ended::moved_by_foldaway:
      out << printable(name) << " was moved by Run " << look.move->run_id << " (Rule \""
          << printable(look.move->rule_name) << "\") from " << display_path(look.move->original, home) << ".\n";
      break;
    case FixLook::Ended::in_source:
      out << printable(name) << " is in the Source folder " << display_path(look.path.parent_path(), home) << ".\n";
      break;
  }
}

void print_fix_folder(const FixFolder& folder, const std::string& typed, const FixLook& look,
                      const std::filesystem::path& home, std::ostream& out, std::ostream& err) {
  switch (folder.ended) {
    case FixFolder::Ended::not_usable:
      err << "\"" << printable(typed)
          << "\" is not a folder foldaway can use: type a full path starting with / or ~/, with no \"..\". Nothing "
             "was moved.\n";
      return;
    case FixFolder::Ended::cannot_go_there:
      print_cannot_go_there(folder.folder, *folder.problem, folder.detail, home, err);
      return;
    case FixFolder::Ended::record_unreadable:
      print_nothing_moved(folder.database_error, err);
      return;
    case FixFolder::Ended::usable:
      break;
  }
  switch (folder.offer) {
    case FixFolder::Offer::rules_file_covers:
      out << "Your rules.toml sends ." << printable(look.extension) << " to " << printable(folder.covering_rule)
          << ". Edit it to change that.\n";
      break;
    case FixFolder::Offer::learned_rule_sends:
      print_already_sends(*folder.learned, look.extension, home, out);
      break;
    case FixFolder::Offer::none:
    case FixFolder::Offer::ask:
      break;
  }
}

void print_fix(const FixReport& report, const FixLook& look, const std::filesystem::path& folder,
               const std::filesystem::path& home, std::ostream& out, std::ostream& err) {
  const std::string name = report.path.filename().string();
  switch (report.ended) {
    case FixReport::Ended::session_failed:
      err << session_error_line(*report.session_error, home) << "\n";
      return;
    case FixReport::Ended::held_for_review:
      print_recovery(report.recovery, home, out);
      print_held(report.path, report.held_by, home, err);
      return;
    case FixReport::Ended::changed_while_answered:
      print_recovery(report.recovery, home, out);
      err << printable(name) << " changed while you answered, so nothing was moved. Run \"foldaway fix\" again.\n";
      return;
    case FixReport::Ended::cannot_go_there:
      print_recovery(report.recovery, home, out);
      print_cannot_go_there(folder, *report.problem, report.detail, home, err);
      return;
    case FixReport::Ended::record_unreadable:
      print_recovery(report.recovery, home, out);
      print_nothing_moved(report.database_error, err);
      return;
    case FixReport::Ended::tried:
      break;
  }

  print_recovery(report.recovery, home, out);
  const FixOutcome& outcome = report.outcome;
  if (outcome.done) {
    out << "Moved " << display_path(report.path, home) << " -> " << display_path(outcome.destination, home) << "\n";
  } else if (outcome.needs_review) {
    out << printable(name) << ": needs review, " << printable(outcome.detail) << "; it may now be at "
        << display_path(outcome.destination, home) << "; " << review_resolve_hint(outcome.move_id) << "\n";
  } else if (outcome.skip) {
    out << printable(name) << ": left alone, " << describe(*outcome.skip);
    if (!outcome.detail.empty()) out << " (" << printable(outcome.detail) << ")";
    out << "\n";
  }
  if (!outcome.database_error.empty()) {
    err << "foldaway: stopped because the record could not be saved: " << printable(outcome.database_error)
        << (outcome.done ? ". The file did move.\n" : ". The file was not touched.\n");
    return;
  }
  if (!outcome.done) return;

  switch (report.learning) {
    case FixReport::Learning::not_asked:
      break;
    case FixReport::Learning::already_sent:
      print_already_sends(*report.learned_rule, look.extension, home, out);
      break;
    case FixReport::Learning::added:
      // Short lines, so each fits an 80-column terminal for typical paths (ticket 40).
      out << "Added " << describe_learned_rule(*report.learned_rule, home) << ".\n"
          << "From now on, idle ." << printable(look.extension)
          << " files go there; Rules in your rules file still win.\n"
          << "\"foldaway rules learned\" lists Learned rules.\n";
      print_switched_off(report.switched_off, home, out);
      break;
    case FixReport::Learning::not_saved:
      err << "foldaway: the Learned rule could not be saved: " << printable(report.learning_error)
          << ". The file did move.\n";
      break;
  }
  out << "Receipt saved: \"foldaway log\" shows it.\n\"foldaway undo --run " << *outcome.run_id
      << "\" puts it back where foldaway first found it.\n";
}

}  // namespace foldaway
