#include "cli.hpp"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include "clock.hpp"
#include "config.hpp"
#include "rules.hpp"
#include "database.hpp"
#include "filesystem.hpp"
#include "mover.hpp"
#include "notify.hpp"
#include "paths.hpp"
#include "planner.hpp"
#include "printable.hpp"
#include "prompt.hpp"
#include "run_safety.hpp"
#include "start_command.hpp"
#include "receipt.hpp"
#include "session.hpp"
#include "session_report.hpp"
#include "hooks.hpp"
#include "undo_command.hpp"
#include "review_hint.hpp"
#include "service_check.hpp"
#include "looking.hpp"
#include "looking_text.hpp"
#include "record_edits.hpp"
#include "record_edits_text.hpp"
#include "fix_command.hpp"
#include "why_command.hpp"
#include "version.hpp"
#include "text.hpp"

namespace foldaway {
namespace {

// Prints what the Rules module found worth saying: a default rules file made goes to stdout; the default Rules used in
// memory and a Source folder left out go to stderr (a notice about the setup, not part of the result: stdout holds
// only the Plan or the list).
void print_rules_notices(const std::vector<RulesNotice>& notices, const std::filesystem::path& home,
                         std::ostream& out, std::ostream& err) {
  for (const RulesNotice& notice : notices) {
    switch (notice.kind) {
      case RulesNotice::Kind::created_default_file:
        out << "Created a default rules file at " << printable(notice.path.string()) << "\n";
        break;
      case RulesNotice::Kind::using_default_rules:
        err << "No rules file yet at " << printable(notice.path.string())
            << "; using the default Rules. Run \"foldaway rules check\" to create it.\n";
        break;
      case RulesNotice::Kind::data_folder_left_out:
        err << "Source folder " << display_path(notice.path, home)
            << " is foldaway's own data folder, so it is never tidied.\n";
        break;
    }
  }
}

// Reads the Rules for purpose and prints its notices, then each problem, escaped. Returns nothing if the Rules cannot
// be used.
std::optional<Rules> read_rules(const std::filesystem::path& home, RulesPurpose purpose, std::ostream& out,
                                std::ostream& err) {
  Rules rules = Rules::read(home, purpose);
  print_rules_notices(rules.notices(), home, out, err);
  for (const std::string& line : rules.problems()) err << printable(line) << "\n";
  if (!rules.usable()) return std::nullopt;
  return rules;
}

// `rules check`: make sure a rules file exists, then report whether it is valid. Returns the exit status.
int rules_check(const std::filesystem::path& home, std::ostream& out, std::ostream& err) {
  const std::optional<Rules> rules = read_rules(home, RulesPurpose::check, out, err);
  if (!rules) return 1;
  out << "Rules file " << printable(rules_file_path(home).string()) << " is valid: "
      << count(rules->file().rules.size(), "Rule", "Rules") << "\n";
  for (const auto& source : rules->file().sources) out << "Source folder: " << printable(source.string()) << "\n";
  return 0;
}

// Whether the questions can be asked: standard input is a terminal, or a test hook says to take it as one.
bool has_terminal(const Hooks& hooks) { return hooks.assume_terminal || input_is_terminal(); }

// Prints each Source folder that could not be read. Returns true if there were any.
bool report_source_problems(const Plan& plan, const std::filesystem::path& home, std::ostream& err) {
  for (const SourceProblem& p : plan.problems) err << source_problem_message(p, home) << "\n";
  return !plan.problems.empty();
}

// Prints one item the Plan or the Mover left alone, with its reason and any Rule.
void print_left_alone(const Decision& d, SkipReason reason, const std::string& detail, std::ostream& out) {
  out << "  " << printable(d.source.filename().string()) << ": left alone, " << describe(reason);
  if (!detail.empty()) out << " (" << printable(detail) << ")";
  if (!d.rule_name.empty()) out << " (Rule \"" << printable(d.rule_name) << "\")";
  out << "\n";
}

// `run --dry-run`: print the Plan. Changes no file and records nothing; a dry run is not a Run.
int dry_run(const std::filesystem::path& home, const Hooks& hooks, std::ostream& out, std::ostream& err) {
  std::optional<Rules> rules = read_rules(home, RulesPurpose::preview, out, err);
  if (!rules) return 1;
  RealFilesystem filesystem;
  SystemClock clock;
  // The Plan a Run would make now; a Record that cannot be read leaves out what it holds back, with a warning.
  print_rules_notices(rules->leave_out_own_data_folder(filesystem), home, out, err);
  const PreviewPlan preview = Planner::preview(home, *rules, filesystem, clock, hooks, "the dry run");
  if (preview.warning) err << "foldaway: " << printable(*preview.warning) << "\n";
  const Plan& plan = preview.plan;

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
  return report_source_problems(plan, home, err) ? 1 : 0;
}

// After a Run that moved files and finished its record (which saved its Receipt), says how to see and undo it.
void point_to_receipt(const RunOutcome& outcome, std::ostream& out) {
  if (!outcome.run_id || outcome.moved_count() == 0 || !outcome.database_error.empty()) return;
  out << "Receipt saved: \"foldaway log\" shows it; \"foldaway undo --run " << *outcome.run_id
      << "\" puts these files back.\n";
}

// Whether nothing at all is at this path: not a file, folder or link (even a broken one), and no error looking.
bool nothing_at(const std::filesystem::path& path) {
  std::error_code error;
  return std::filesystem::symlink_status(path, error).type() == std::filesystem::file_type::not_found;
}

// `run`: carry out the Plan. Never asks a question, except that backlog (`--backlog`) asks the Backlog question
// again first, which needs a terminal. Holds the Lock from before planning until the last Move is recorded, so two
// file-changing commands never overlap. scheduled is `--scheduled`, given only by the timer (never with backlog).
int real_run(const std::filesystem::path& home, bool scheduled, bool backlog, const Hooks& hooks, std::ostream& out,
             std::ostream& err) {
  if (backlog && !has_terminal(hooks)) {
    err << needs_terminal_message("foldaway run --backlog") << "\n";
    return 1;
  }
  // A timer Run takes the Lock before reading the rules file, so if another command is at work it exits quietly
  // whatever state the rules file is in meanwhile (the other command may be `start` rewriting it). A manual Run
  // reads the rules first, so a missing rules file makes nothing on disk.
  std::optional<Rules> rules;
  if (!scheduled) {
    rules = read_rules(home, RulesPurpose::run, out, err);
    if (!rules) return 1;
  }
  // A timer Run before setup ever ran (no rules file and no data folder) has no Rules to tidy by and no record to save
  // that in, so it makes nothing at all and exits 0, printing why for the service's log; `status` works the reason
  // out from the disk. Checked before the Lock, which lives in the data folder: with no data folder, no other command
  // can be holding it. Anything else there (even a link or a path that cannot be looked at) counts as set up, so the
  // run goes on and reports it. Once the data folder exists, a missing rules file is saved as the last error below.
  if (scheduled && nothing_at(rules_file_path(home)) && nothing_at(data_folder(home))) {
    err << printable(no_rules_file_text(rules_file_path(home))) << "\n";
    return 0;
  }

  // A timer Run that finds the Lock held says nothing: the timer tries again in 30 minutes.
  const std::unique_ptr<Filesystem> disk = command_filesystem(hooks);
  Filesystem& filesystem = *disk;
  SystemClock clock;
  std::optional<LockedSession> session;
  try {
    auto taken = LockedSession::take(home, LockedSession::IfNoRecord::create,
                                     scheduled ? LockedSession::WhenHeld::give_up_quietly
                                               : LockedSession::WhenHeld::refuse,
                                     filesystem, clock);
    if (std::holds_alternative<LockedSession::NotOpened>(taken)) return 0;
    session.emplace(std::move(std::get<LockedSession>(taken)));
    session->open_record();
  } catch (const SessionError& e) {
    err << session_error_line(e, home) << "\n";
    return 1;
  }
  // The last error is saved through the Record. A save that fails is said on err and counted as the record not being
  // written (false), but never stops the readable Source folders being tidied.
  const auto save_last_error = [&](const std::vector<std::string>& lines) {
    try {
      session->record().save_last_error(lines, clock.now());
    } catch (const DatabaseError& e) {
      err << "foldaway: could not save the last error: " << printable(e.what()) << "\n";
      return false;
    }
    return true;
  };
  // A timer Run opens the database before reading the rules file, so a rules file it cannot use is saved as the last
  // error and `status` can say why the timer did nothing (nobody reads the timer's own output). Once it is in the
  // record the timer's run exits 0, as for every other problem already recorded; 1 only if it could not be saved.
  if (scheduled) {
    Rules timer_rules = Rules::read(home, RulesPurpose::run);
    if (!timer_rules.usable()) {
      for (const std::string& line : timer_rules.problems()) err << printable(line) << "\n";
      return save_last_error(timer_rules.problems()) ? 0 : 1;
    }
    rules.emplace(std::move(timer_rules));
  }
  print_rules_notices(rules->leave_out_own_data_folder(filesystem), home, out, err);
  // Any Run that stopped part way is settled before this one plans anything, so a file it left where it was is
  // planned again below, and one it moved is not.
  try {
    print_recovery(session->recover(), home, out);
  } catch (const SessionError& e) {
    err << session_error_line(e, home) << "\n";
    return 1;
  }
  const bool recovered_needs_review = session->recovery().any_needs_review();
  // Asked under the Lock and before planning, so a Yes tidies the Backlog in this same Run.
  if (backlog) {
    try {
      ask_backlog_again(session->record(), std::cin, out);
    } catch (const DatabaseError& e) {
      err << "foldaway: " << printable(e.what()) << "; nothing was moved.\n";
      return 1;
    }
  }
  // A file at a path of a Move that needs review (one recovery just flagged too) is left alone until a person looks,
  // and a file in the Backlog for good. The Learned rules come after the hand-written Rules, so they lose every tie.
  std::optional<RunPlan> run_plan;
  try {
    run_plan.emplace(Planner::for_run(*session, *rules, hooks));
  } catch (const DatabaseError& e) {
    err << "foldaway: " << printable(e.what()) << "; nothing was moved.\n";
    save_last_error({std::string(e.what()) + "; nothing was moved."});
    return 1;
  }
  const Plan& plan = run_plan->plan;
  RunOutcome outcome;
  try {
    outcome = session->mover(run_plan->planner).carry_out(plan, rules->file());
  } catch (const DatabaseError& e) {
    // Only the intent record can fail this way, before any file is touched. A Source folder that could not be read
    // is still reported, and saved as the last error if the database takes it.
    err << "foldaway: " << printable(e.what()) << "; nothing was moved.\n";
    std::vector<std::string> lines = source_problem_lines(plan, home);
    lines.push_back(std::string(e.what()) + "; nothing was moved.");
    save_last_error(lines);
    report_source_problems(plan, home, err);
    return 1;
  }
  // The last error: what this Run could not read, and a record it could not finish. A Run that read every Source
  // folder and recorded everything clears it, so `status` never shows an error that is over.
  std::vector<std::string> error_lines = source_problem_lines(plan, home);
  if (!outcome.database_error.empty()) {
    error_lines.push_back("stopped because the record could not be saved: " + outcome.database_error);
  }
  const bool last_error_saved = save_last_error(error_lines);

  // Every item in Plan order, under its Source folder: what moved, and what was left alone and why (by the Plan, by
  // the last check, or because the Run stopped first).
  std::map<const Decision*, const MoveOutcome*> by_decision;
  for (const MoveOutcome& m : outcome.moves) by_decision[m.decision] = &m;
  std::size_t moved = 0;
  std::size_t review = 0;  // Moves whose outcome is unknown (an unexpected rename error): the file may have moved
  const std::filesystem::path* heading = nullptr;
  for (const Decision& d : plan.decisions) {
    if (!heading || *heading != d.source_folder) {
      heading = &d.source_folder;
      out << "Source folder " << display_path(d.source_folder, home) << "\n";
    }
    const auto it = by_decision.find(&d);
    const MoveOutcome* m = it == by_decision.end() ? nullptr : it->second;
    if (m && m->moved()) {
      ++moved;
      out << "  " << printable(d.source.filename().string()) << " -> " << display_path(m->destination, home)
          << " (Rule \"" << printable(d.rule_name) << "\")\n";
    } else if (m && m->needs_review) {
      ++review;
      out << "  " << printable(d.source.filename().string()) << ": needs review, " << printable(m->detail)
          << "; it may now be at " << display_path(m->destination, home) << " (Rule \"" << printable(d.rule_name)
          << "\"); " << review_resolve_hint(m->move_id) << "\n";
    } else if (m && m->skip) {
      print_left_alone(d, *m->skip, m->detail, out);
    } else if (d.skip) {
      print_left_alone(d, *d.skip, d.detail, out);
    } else {
      out << "  " << printable(d.source.filename().string()) << ": left alone, not tried (the Run stopped first)";
      if (!d.rule_name.empty()) out << " (Rule \"" << printable(d.rule_name) << "\")";
      out << "\n";
    }
  }
  const std::size_t left = plan.decisions.size() - moved - review;
  out << (moved == 0 ? std::string("Nothing moved") : "Moved " + count(moved, "file", "files"));
  if (review > 0) out << "; " << count(review, "file needs", "files need") << " review";
  if (left > 0) out << "; " << count(left, "item", "items") << " left alone";
  out << ".\n";
  point_to_receipt(outcome, out);
  report_source_problems(plan, home, err);
  if (!outcome.database_error.empty()) {
    err << "foldaway: stopped because the record could not be saved: " << printable(outcome.database_error)
        << ". The files listed above as moved did move; the rest were not touched.\n";
  }
  // Last, and best effort: it never changes the outcome. The Lock is let go first, since every Move is recorded and
  // waiting on the banner must not turn another Run away.
  session.reset();
  if (moved > 0) notify_moved(moved, outcome.database_error.empty(), hooks.notify_file);
  if (!last_error_saved) return 1;
  // A manual Run exits 1 when recovery flagged a Move as needing review, as for one of its own Moves.
  if (recovered_needs_review && !scheduled) return 1;
  return run_exit_status(plan, outcome, scheduled);
}

// `start`: first-time setup. Makes the default rules file if there is none (never replacing one), prints a dry-run
// summary, asks the Backlog question and ends with how to start the timer. Moves no file. Needs a terminal, which it
// checks before making anything. Holds the Lock from before the rules file is made until the answer is saved, so a
// timer Run cannot move the Backlog while the question waits.
int start(const std::filesystem::path& home, const Hooks& hooks, std::ostream& out, std::ostream& err) {
  if (!has_terminal(hooks)) {
    err << needs_terminal_message("foldaway start") << "\n";
    return 1;
  }
  // No Recovery: setup moves no file, so it leaves any Run that stopped part way for the next Run to settle. Its
  // Filesystem is the plain disk (the test-steered one reaches only `run`, `undo` and `fix`).
  RealFilesystem filesystem;
  SystemClock clock;
  std::optional<LockedSession> session;
  try {
    auto taken = LockedSession::take(home, LockedSession::IfNoRecord::create, LockedSession::WhenHeld::refuse,
                                     filesystem, clock);
    session.emplace(std::move(std::get<LockedSession>(taken)));
  } catch (const SessionError& e) {
    err << session_error_line(e, home) << "\n";
    return 1;
  }
  std::optional<Rules> rules = read_rules(home, RulesPurpose::setup, out, err);
  if (!rules) return 1;
  try {
    session->open_record();
  } catch (const SessionError& e) {
    err << session_error_line(e, home) << "\n";
    return 1;
  }

  // The summary shows every file the rules would move now, the Backlog included: the question is about them.
  print_rules_notices(rules->leave_out_own_data_folder(filesystem), home, out, err);
  // A Source folder that could not be read is reported (its files are not in the summary) and makes the exit status
  // 1, as for a dry run; the question is still asked, about the folders that were read.
  bool source_problems = false;
  try {
    // The summary shows what a Run would do, Learned rules included, but the Backlog shown, not held back.
    const Plan plan = Planner::setup_summary(*session, *rules, hooks);
    print_plan_summary(plan, home, out);
    source_problems = report_source_problems(plan, home, err);
    ask_backlog_at_start(session->record(), plan.planned_at, std::cin, out);
  } catch (const DatabaseError& e) {
    err << "foldaway: " << printable(e.what()) << "\n";
    return 1;
  }
  session.reset();
  print_timer_advice(out);
  return source_problems ? 1 : 0;
}

// Looking (looking.hpp): runs one Looking command and renders its report on out. The exit status for every Looking
// command, in one place: 0, or 1 when the Record cannot be read, said on err and with nothing on out.
template <typename Look, typename Render>
int look(Look look_up, Render render, std::ostream& err) {
  try {
    render(look_up());
    return 0;
  } catch (const RecordUnreadable& e) {
    err << "foldaway: " << printable(e.what()) << "\n";
    return 1;
  }
}

// Record edits (record_edits.hpp): whether the edit is made, or was already (exit status 0), rather than there being
// nothing to edit (1).
bool edit_made(const ReviewResolveReport& report) {
  return report.outcome == ReviewResolveReport::Outcome::resolved ||
         report.outcome == ReviewResolveReport::Outcome::already_resolved;
}
bool edit_made(const LearnedSwitchReport& report) { return report.switched.has_value(); }

// Runs one Record edit and renders its report. The exit status for every Record edit, in one place: 0 when the edit is
// made (edit_made), 1 when there is nothing to edit, and 1 when the Record cannot be read, as for a Looking command.
template <typename Edit, typename Render>
int edit(Edit change, Render render, std::ostream& err) {
  bool made = false;
  const int status = look(change,
                          [&](const auto& report) {
                            render(report);
                            made = edit_made(report);
                          },
                          err);
  return status != 0 || !made ? 1 : 0;
}

// `unsorted`: list the Unsorted files, the plain files no Rule matches. Folders and links are not files to sort,
// so they are not listed. Reads only. The list is for people, not scripts: paths are shortened with "~" and escaped
// (see printable), so a line is not a path a script can use as it is.
int unsorted(const std::filesystem::path& home, std::ostream& out, std::ostream& err) {
  std::optional<Rules> rules = read_rules(home, RulesPurpose::preview, out, err);
  if (!rules) return 1;
  RealFilesystem filesystem;
  SystemClock clock;
  // Only which Rule matches matters here, so the Plan skips dates, destinations and the readiness wait.
  print_rules_notices(rules->leave_out_own_data_folder(filesystem), home, out, err);
  // A file a Learned rule matches is not unsorted. A database that cannot be read leaves them out, with a warning.
  const auto cannot_read = [&](const std::exception& e) {
    err << "foldaway: " << printable(e.what()) << "; the list leaves out any Learned rules.\n";
  };
  try {
    if (const std::optional<UnlockedSession> session = UnlockedSession::open(home)) {
      rules->add_learned_rules(session->record());
    }
  } catch (const SessionError& e) {
    cannot_read(e);
  } catch (const DatabaseError& e) {
    cannot_read(e);
  }
  const Plan plan = Planner::match_only(rules->file(), filesystem, clock);

  std::size_t found = 0;
  for (const Decision& d : plan.decisions) {
    if (d.skip != SkipReason::no_matching_rule) continue;
    ++found;
    out << display_path(d.source, home) << "\n";
  }
  out << "No Rule matches " << count(found, "file", "files") << ".\n";
  return report_source_problems(plan, home, err) ? 1 : 0;
}

}  // namespace

int run_cli(std::span<const std::string> args, std::ostream& out, std::ostream& err) {
  CLI::App app{
      "foldaway tidies your Downloads once you're done with them, shows you what it moved, and puts anything back.",
      "foldaway"};
  app.set_version_flag("--version", std::string("foldaway ") + FOLDAWAY_VERSION);

  app.require_subcommand(0, 1);  // one command per call, so a later command's status cannot hide an earlier failure

  int status = 0;
  const std::filesystem::path home = home_folder();
  const Hooks hooks = read_hooks();
  CLI::App* rules = app.add_subcommand("rules", "Work with the rules file");
  rules->require_subcommand(1);
  rules->add_subcommand("check", "Check the rules file for mistakes")->callback([&] {
    status = rules_check(home, out, err);
  });
  CLI::App* learned = rules->add_subcommand("learned", "List the Learned rules that \"foldaway fix\" added");
  learned->require_subcommand(0, 1);
  std::optional<LearnedSwitch> learned_switch;
  std::int64_t learned_id = 0;
  for (const bool on : {false, true}) {
    CLI::App* change = learned->add_subcommand(on ? "on" : "off", on ? "Turn a Learned rule on" : "Turn a Learned rule off");
    change->add_option("id", learned_id, "The Learned rule's number, as \"foldaway rules learned\" lists it")
        ->required();
    change->callback([&, on] { learned_switch = LearnedSwitch{learned_id, on}; });
  }
  // Runs after an on or off below it, which only says which one to switch.
  learned->callback([&] {
    if (learned_switch) {
      status = edit([&] { return record_edits::switch_learned_rule(home, *learned_switch); },
                    [&](const LearnedSwitchReport& report) { print_learned_switch(report, home, out, err); }, err);
      return;
    }
    status = look([&] { return looking::learned_rules(home); },
                  [&](const LearnedRulesReport& report) { print_learned_rules(report, home, out); }, err);
  });

  bool dry = false;
  CLI::App* run = app.add_subcommand("run", "Tidy the Source folders now");
  run->add_flag("--dry-run", dry, "Print the Plan and change nothing");
  bool scheduled = false;
  // Given only by the Homebrew service's timer, so it is left out of the help (an empty group hides an option).
  run->add_flag("--scheduled", scheduled, "Run from the timer: skip quietly if another command holds the lock")
      ->group("");
  bool backlog = false;
  run->add_flag("--backlog", backlog, "Ask again whether to tidy the Backlog (the files there at setup)")
      ->excludes("--dry-run")
      ->excludes("--scheduled");
  run->callback([&] {
    status = dry ? dry_run(home, hooks, out, err) : real_run(home, scheduled, backlog, hooks, out, err);
  });

  app.add_subcommand("start", "First-time setup: make the rules file, show what would move, and ask about the "
                              "Backlog")
      ->callback([&] { status = start(home, hooks, out, err); });

  app.add_subcommand("unsorted", "List files no Rule matches")->callback([&] {
    status = unsorted(home, out, err);
  });

  bool full = false;
  CLI::App* log_command = app.add_subcommand("log", "List Receipts of the Runs that moved files, newest first");
  log_command->add_flag("--full", full, "List every file each Run moved");
  log_command->callback([&] {
    status = look([&] { return looking::log(home); },
                  [&](const LogReport& report) { print_log(report, home, full, out); }, err);
  });

  std::optional<std::int64_t> undo_run;
  CLI::App* undo = app.add_subcommand("undo", "Put back the files of the last Run that moved files, or of Run N");
  // Any whole number is taken: one that names no Run (0, a negative) gets the same plain "There is no Run N".
  undo->add_option("--run", undo_run, "The number of the Run to undo, as \"foldaway log\" shows it");
  undo->callback([&] {
    const std::unique_ptr<Filesystem> filesystem = command_filesystem(hooks);
    status = undo_command(home, undo_run, *filesystem, out, err);
  });

  std::string fix_file;
  CLI::App* fix = app.add_subcommand("fix", "Move one file where it should have gone, and maybe learn from it");
  fix->add_option("file", fix_file, "The file: one foldaway moved, or one still in a Source folder")->required();
  fix->callback([&] {
    // The questions need a terminal; without one nothing is read, looked at or made.
    if (!has_terminal(hooks)) {
      err << "\"foldaway fix\" asks where the file should go, so it needs a terminal. Run it in Terminal.\n";
      status = 1;
      return;
    }
    std::optional<Rules> rules = read_rules(home, RulesPurpose::fix, out, err);
    if (!rules) {
      status = 1;
      return;
    }
    RealFilesystem filesystem;
    print_rules_notices(rules->leave_out_own_data_folder(filesystem), home, out, err);
    const std::unique_ptr<Filesystem> command_disk = command_filesystem(hooks);
    status = fix_command(home, rules->file(), fix_file, *command_disk, std::cin, out, err);
  });

  std::string why_target;
  CLI::App* why = app.add_subcommand("why", "Say which Rule moved a file, or why it was left alone");
  why->add_option("file", why_target, "A path, or just a file name, current or from before foldaway moved it")
      ->required();
  why->callback([&] {
    std::optional<Rules> rules = read_rules(home, RulesPurpose::preview, out, err);
    if (!rules) {
      status = 1;
      return;
    }
    RealFilesystem filesystem;
    SystemClock clock;
    print_rules_notices(rules->leave_out_own_data_folder(filesystem), home, out, err);
    const PreviewPlan preview = Planner::preview(home, *rules, filesystem, clock, hooks, "\"foldaway why\"");
    if (preview.warning) err << "foldaway: " << printable(*preview.warning) << "\n";
    status = why_command(home, preview.plan, rules->file(), why_target, out, err);
  });

  app.add_subcommand("status", "Say whether foldaway is working: the timer, the last Run, the last error and "
                               "what needs review")
      ->callback([&] {
        status = look([&] { return looking::status(home, hooks.launchctl.value_or(kLaunchctlProgram)); },
                      [&](const StatusReport& report) { print_status(report, home, out); }, err);
      });

  CLI::App* review = app.add_subcommand("review", "Close a Move that needs review");
  review->require_subcommand(1);
  std::int64_t review_move = 0;
  CLI::App* resolve = review->add_subcommand(
      "resolve", "Mark a Move that needs review resolved, once you have looked; never touches a file");
  resolve->add_option("id", review_move, "The Move's number, as \"foldaway log\" shows it")->required();
  resolve->callback([&] {
    status = edit([&] { return record_edits::review_resolve(home, review_move, SystemClock()); },
                  [&](const ReviewResolveReport& report) { print_review_resolve(report, home, out, err); }, err);
  });

  if (args.size() <= 1) {
    out << app.help();
    return 0;
  }

  // CLI11 wants the arguments after the program name, in reverse order.
  std::vector<std::string> rest(args.begin() + 1, args.end());
  std::reverse(rest.begin(), rest.end());
  try {
    app.parse(std::move(rest));
  } catch (const CLI::ParseError& e) {
    return app.exit(e, out, err);
  }
  return status;
}

}  // namespace foldaway
