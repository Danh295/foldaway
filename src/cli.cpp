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
#include "journal.hpp"
#include "filesystem.hpp"
#include "mover.hpp"
#include "notify.hpp"
#include "paths.hpp"
#include "planner.hpp"
#include "printable.hpp"
#include "prompt.hpp"
#include "run_safety.hpp"
#include "tidying.hpp"
#include "tidying_text.hpp"
#include "questions_text.hpp"
#include "session.hpp"
#include "session_report.hpp"
#include "hooks.hpp"
#include "review_hint.hpp"
#include "service_check.hpp"
#include "looking.hpp"
#include "looking_text.hpp"
#include "record_edits.hpp"
#include "record_edits_text.hpp"
#include "tidying_fix.hpp"
#include "tidying_fix_text.hpp"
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

// The clock a command that plans (a manual Run, a dry run, `start`, `why`) plans with. Just before the readiness
// check's wait, it writes to says (standard error, so standard output keeps only the result) that it is waiting, so a
// command in a terminal does not look as if it has hung. Nothing is said for a wait of 0 (a test hook's), nor
// without says.
class SayingClock final : public Clock {
 public:
  explicit SayingClock(std::ostream* says) : says_(says) {}
  std::chrono::system_clock::time_point now() const override { return clock_.now(); }
  void wait(std::chrono::seconds how_long) const override {
    if (says_ != nullptr && how_long.count() > 0) {
      *says_ << "Checking that files have finished downloading...\n" << std::flush;
    }
    clock_.wait(how_long);
  }

 private:
  SystemClock clock_;
  std::ostream* says_;
};

// Where a command says it is waiting: err when it is a terminal (or a test hook says to take it as one), else nowhere.
std::ostream* waiting_said_on(const Hooks& hooks, std::ostream& err) {
  return hooks.assume_terminal || error_is_terminal() ? &err : nullptr;
}

// The exit status of each Looking command, worked out from its report: the rules for every Looking command, in one
// place (with look below). A Source folder that could not be read makes it 1; `why` is 1 when it found nothing.
int exit_status(const StatusReport&) { return 0; }
int exit_status(const LogReport&) { return 0; }
int exit_status(const LearnedRulesReport&) { return 0; }
int exit_status(const DryRunReport& report) { return report.plan.problems.empty() ? 0 : 1; }
int exit_status(const UnsortedReport& report) { return report.problems.empty() ? 0 : 1; }
int exit_status(const WhyReport& report) { return report.found() ? 0 : 1; }
// The Record edits, run through look too: 0 when the edit is made (or the review was already resolved), 1 when there
// is nothing to edit.
int exit_status(const ReviewResolveReport& report) {
  return report.outcome == ReviewResolveReport::Outcome::resolved ||
                 report.outcome == ReviewResolveReport::Outcome::already_resolved
             ? 0
             : 1;
}
int exit_status(const LearnedSwitchReport& report) { return report.switched ? 0 : 1; }

// Looking (looking.hpp) and Record edits (record_edits.hpp): runs one command, renders its report and returns its
// exit_status; or 1 when the Record cannot be read (status, log, rules learned and the Record edits need it), said on
// err and with nothing on out.
template <typename Look, typename Render>
int look(Look look_up, Render render, std::ostream& err) {
  try {
    const auto report = look_up();
    render(report);
    return exit_status(report);
  } catch (const RecordUnreadable& e) {
    err << "foldaway: " << printable(e.what()) << "\n";
    return 1;
  }
}

// `run --dry-run`: print the Plan. Changes no file and records nothing; a dry run is not a Run.
int dry_run(const std::filesystem::path& home, const Hooks& hooks, std::ostream& out, std::ostream& err) {
  std::optional<Rules> rules = read_rules(home, RulesPurpose::preview, out, err);
  if (!rules) return 1;
  const SayingClock clock(waiting_said_on(hooks, err));
  return look([&] { return looking::dry_run(home, *rules, clock, hooks); },
              [&](const DryRunReport& report) {
                print_rules_notices(report.left_out, home, out, err);
                print_dry_run(report, home, out, err);
              },
              err);
}

// The exit status of a real `run`, from its report: today's rules, in one place. A Run that stopped before planning
// exits 1, except a timer Run before setup or with the Lock held (0), and a timer Run whose unusable rules file was
// saved as the last error (0; 1 only if it could not be saved). A Run that carried out its Plan exits 1 when the last
// error could not be saved or the record could not be finished. A manual Run also exits 1 when Recovery flagged a
// Move as needing review (as for one of its own Moves), a Source folder could not be read, or a Move ended in "move
// failed" or needs review. A timer Run exits 0 for what is already in the record (the last error, failed and
// needs-review Moves), so the timer's log is not filled with failures nobody reads.
int run_exit_status(const RunReport& report) {
  using Ended = RunReport::Ended;
  switch (report.ended) {
    case Ended::before_setup:
    case Ended::lock_held:
      return 0;
    case Ended::rules_unusable:
      return report.scheduled && !report.last_error_not_saved ? 0 : 1;
    case Ended::session_failed:
    case Ended::record_unreadable:
    case Ended::intent_not_saved:
    case Ended::question_failed:
      return 1;
    case Ended::carried_out:
      break;
  }
  if (report.last_error_not_saved) return 1;
  if (report.recovery.any_needs_review() && !report.scheduled) return 1;
  if (!report.record_error.empty()) return 1;
  if (report.scheduled) return 0;
  const bool move_failed = std::any_of(report.items.begin(), report.items.end(), [](const RunItem& item) {
    return item.skip == SkipReason::move_failed || item.result == RunItem::Result::needs_review;
  });
  return report.source_problems.empty() && !move_failed ? 0 : 1;
}

// `run --backlog`, the CLI's part: the look (tidying.hpp), Recovery's outcome, the Backlog question asked at the
// terminal (with no cutoff saved, nothing to ask), the answer, then the Run. All under the Lock: after Recovery and
// before planning, so a Yes tidies the Backlog in this same Run.
RunReport backlog_run(const std::filesystem::path& home, Filesystem& filesystem, const Clock& clock,
                      const Hooks& hooks, std::ostream& out) {
  std::variant<tidying::BacklogQuestion, RunReport> looked = tidying::look_backlog(home, filesystem, clock, hooks);
  if (RunReport* ended = std::get_if<RunReport>(&looked)) {
    // Recovery's outcome is shown here as on every other path (the caller's rendering leaves it out): it is empty
    // unless the cutoff could not be read after Recovery ran.
    print_recovery(ended->recovery, home, out);
    return std::move(*ended);
  }
  tidying::BacklogQuestion& question = std::get<tidying::BacklogQuestion>(looked);
  print_recovery(question.report().recovery, home, out);
  const bool asked = question.cutoff().has_value();
  bool tidy = false;
  if (!asked) {
    print_no_backlog(out);
  } else {
    print_backlog_intro_again(*question.cutoff(), out);
    tidy = ask_yes_no(std::cin, out, kBacklogQuestion);
  }
  std::variant<tidying::OpenRun, RunReport> answered = std::move(question).answer(tidy);
  if (RunReport* ended = std::get_if<RunReport>(&answered)) return std::move(*ended);
  if (asked) print_backlog_answer_again(tidy, out);
  return std::move(std::get<tidying::OpenRun>(answered)).finish();
}

// `undo`'s exit status: 0 when everything asked for went back (or there was nothing to do), 1 when anything was left
// where it is, the undo could not start or finish, or Run N cannot be undone. Once Recovery has run, a Move it flagged
// as needing review makes it 1, as one of undo's own would.
int undo_exit_status(const UndoReport& report) {
  using Ended = UndoReport::Ended;
  switch (report.ended) {
    case Ended::session_failed:
    case Ended::not_started:
    case Ended::is_an_undo:
      return 1;
    case Ended::no_such_run:
      if (report.asked) return 1;
      break;
    case Ended::nothing_left:
      break;
    case Ended::tried:
      if (report.left() > 0 || !report.record_error.empty()) return 1;
      break;
  }
  return report.recovery.any_needs_review() ? 1 : 0;
}

// `run`: carry out the Plan (tidying.hpp), render the report and show the banner. Never asks a question, except that
// backlog (`--backlog`) asks the Backlog question again first, which needs a terminal. scheduled is `--scheduled`,
// given only by the timer (never with backlog).
int real_run(const std::filesystem::path& home, bool scheduled, bool backlog, const Hooks& hooks, std::ostream& out,
             std::ostream& err) {
  if (backlog && !has_terminal(hooks)) {
    err << needs_terminal_message("foldaway run --backlog") << "\n";
    return 1;
  }
  const std::unique_ptr<Filesystem> filesystem = command_filesystem(hooks);
  // The timer's Run says nothing about the wait: its output goes to the service log.
  const SayingClock clock(scheduled ? nullptr : waiting_said_on(hooks, err));
  if (backlog) {
    const RunReport report = backlog_run(home, *filesystem, clock, hooks, out);
    print_run_after_question(report, home, out, err);
    if (report.moved() > 0) notify_moved(report.moved(), report.record_error.empty(), hooks.notify_file);
    return run_exit_status(report);
  }
  const RunReport report = tidying::run(home, scheduled, *filesystem, clock, hooks);
  print_run(report, home, out, err);
  // Last, and best effort: it never changes the outcome. The Run has let the Lock go, so waiting on the banner never
  // turns another Run away.
  if (report.moved() > 0) notify_moved(report.moved(), report.record_error.empty(), hooks.notify_file);
  return run_exit_status(report);
}

// fix's exit status: 0 only when the file moved, its record and any Learned rule were saved, and neither look's
// Recovery flagged a Move as needing review.
int fix_exit_status(const FixLook& look, const FixReport& report) {
  if (report.ended != FixReport::Ended::tried) return 1;
  if (!report.outcome.done || !report.outcome.database_error.empty()) return 1;
  if (report.learning == FixReport::Learning::not_saved) return 1;
  return look.recovery.any_needs_review() || report.recovery.any_needs_review() ? 1 : 0;
}

// `fix <file>`: the look, then (the Lock let go) where the file should go and whether to learn from it, then the do
// call. The caller has checked that a terminal answers and read the Rules for fix.
int run_fix(const std::filesystem::path& home, const Rules& rules, const std::string& file, const Hooks& hooks,
            std::istream& in, std::ostream& out, std::ostream& err) {
  const std::unique_ptr<Filesystem> filesystem = command_filesystem(hooks);
  SystemClock clock;
  const FixLook found = tidying::fix_look(home, rules, file, *filesystem, clock);
  print_fix_look(found, home, out, err);
  if (!found.may_ask()) return 1;

  out << "Where should it go? Type a folder starting with / or ~/ (nothing cancels): ";
  const std::string typed = read_answer(in, out);
  if (typed.empty()) {
    out << "Nothing was moved.\n";
    return 1;
  }
  const FixFolder folder = tidying::fix_folder(home, rules, found, typed, *filesystem, clock);
  print_fix_folder(folder, typed, found, home, out, err);
  if (folder.ended != FixFolder::Ended::usable) return 1;
  const bool learn = folder.offer == FixFolder::Offer::ask &&
                     ask_yes_no(in, out,
                                "From now on, move ." + printable(found.extension) + " files to " +
                                    display_path(folder.folder, home) + "?");

  const FixReport report = tidying::fix(home, rules, found, folder.folder, learn, *filesystem, clock);
  print_fix(report, found, folder.folder, home, out, err);
  return fix_exit_status(found, report);
}

// The exit status of `start`, from its report: 1 when setup stopped before the question or the answer could not be
// saved; otherwise 1 when a Source folder could not be read (as for a dry run), else 0.
int start_exit_status(const StartReport& report) {
  if (report.ended != StartReport::Ended::answered) return 1;
  return report.plan->problems.empty() ? 0 : 1;
}

// `start`, what is shown before the question: the rules notices and problems, a session error, the data folder left
// out, the dry-run summary and the Source folders not read; or how setup stopped before the question.
void print_start_look(const StartReport& report, const std::filesystem::path& home, std::ostream& out,
                      std::ostream& err) {
  print_rules_notices(report.rules_notices, home, out, err);
  for (const std::string& line : report.rules_problems) err << printable(line) << "\n";
  if (report.session_error) err << session_error_line(*report.session_error, home) << "\n";
  print_rules_notices(report.left_out, home, out, err);
  if (report.plan) {
    print_plan_summary(*report.plan, home, out);
    print_source_problems(report.plan->problems, home, err);
  }
  if (report.ended == StartReport::Ended::record_unreadable) {
    err << "foldaway: " << printable(report.database_error) << "\n";
  }
}

// `start`: first-time setup. Makes the default rules file if there is none (never replacing one), prints a dry-run
// summary, asks the Backlog question and ends with how to start the timer. Moves no file. Needs a terminal, which it
// checks before making anything. The look holds the Lock from before the rules file is made until the answer is
// saved, so a timer Run cannot move the Backlog while the question waits; the timer advice comes after.
int start(const std::filesystem::path& home, const Hooks& hooks, std::ostream& out, std::ostream& err) {
  if (!has_terminal(hooks)) {
    err << needs_terminal_message("foldaway start") << "\n";
    return 1;
  }
  // Its Filesystem is the plain disk (the test-steered one reaches only `run`, `undo` and `fix`).
  RealFilesystem filesystem;
  const SayingClock clock(waiting_said_on(hooks, err));
  std::variant<tidying::StartQuestion, StartReport> looked = tidying::look_start(home, filesystem, clock, hooks);
  if (const StartReport* ended = std::get_if<StartReport>(&looked)) {
    print_start_look(*ended, home, out, err);
    return start_exit_status(*ended);
  }
  tidying::StartQuestion& question = std::get<tidying::StartQuestion>(looked);
  print_start_look(question.report(), home, out, err);
  print_backlog_intro_at_start(out);
  const bool tidy = ask_yes_no(std::cin, out, kBacklogQuestion);
  const StartReport report = std::move(question).answer(tidy);
  if (report.ended == StartReport::Ended::answer_not_saved) {
    err << "foldaway: " << printable(report.database_error) << "\n";
    return start_exit_status(report);
  }
  print_backlog_answer_at_start(tidy, out);
  print_timer_advice(out);
  return start_exit_status(report);
}

// `unsorted`: list the Unsorted files, the plain files no Rule matches. Reads only.
int unsorted(const std::filesystem::path& home, std::ostream& out, std::ostream& err) {
  std::optional<Rules> rules = read_rules(home, RulesPurpose::preview, out, err);
  if (!rules) return 1;
  SystemClock clock;
  return look([&] { return looking::unsorted(home, *rules, clock); },
              [&](const UnsortedReport& report) {
                print_rules_notices(report.left_out, home, out, err);
                print_unsorted(report, home, out, err);
              },
              err);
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
      status = look([&] { return record_edits::switch_learned_rule(home, *learned_switch); },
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
    SystemClock clock;
    const UndoReport report = tidying::undo(home, undo_run, *filesystem, clock);
    print_undo(report, home, out, err);
    status = undo_exit_status(report);
  });

  std::string fix_file;
  CLI::App* fix = app.add_subcommand("fix", "Move one file where it should have gone, and maybe learn from it");
  fix->add_option("file", fix_file, "A path, or just a file name: one foldaway moved, or one in a Source folder")
      ->required();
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
    status = run_fix(home, *rules, fix_file, hooks, std::cin, out, err);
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
    const SayingClock clock(waiting_said_on(hooks, err));
    status = look([&] { return looking::why(home, *rules, why_target, clock, hooks); },
                  [&](const WhyReport& report) {
                    print_rules_notices(report.left_out, home, out, err);
                    print_why(report, home, why_target, out, err);
                  },
                  err);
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
    status = look([&] { return record_edits::review_resolve(home, review_move, SystemClock()); },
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
