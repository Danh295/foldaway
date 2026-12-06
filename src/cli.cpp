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
#include "command_setup.hpp"
#include "session.hpp"
#include "session_report.hpp"
#include "hooks.hpp"
#include "undo_command.hpp"
#include "review_command.hpp"
#include "service_check.hpp"
#include "status_command.hpp"
#include "fix_command.hpp"
#include "learned_rules.hpp"
#include "why_command.hpp"
#include "version.hpp"
#include "text.hpp"

namespace foldaway {
namespace {

enum class IfMissing { create_default, use_default_in_memory, refuse };

// Loads the rules file. When there is none, `rules check` creates the default one (first use), while read-only
// commands such as a dry run use the default Rules in memory and write nothing. Prints every problem and returns
// nothing if the rules cannot be used; then, if given, problems receives the same lines as plain text (not escaped),
// for a timer Run to save as the last error.
// What a command that needs the rules file says when there is none.
std::string no_rules_file_text(const std::filesystem::path& path) {
  return "No rules file yet at " + path.string() +
         ". Run \"foldaway rules check\" to create the default one, and \"foldaway run --dry-run\" to see what it "
         "would move.";
}

std::optional<LoadResult> load_rules(const std::filesystem::path& home, IfMissing if_missing, std::ostream& out,
                                     std::ostream& err, std::vector<std::string>* problems = nullptr) {
  const auto problem = [&](const std::string& line) {
    err << printable(line) << "\n";
    if (problems) problems->push_back(line);
  };
  const std::filesystem::path path = rules_file_path(home);
  LoadResult loaded;
  std::error_code ec;
  // Not following links: a rules file that is a broken link is a broken rules file, not a missing one.
  const bool missing = std::filesystem::symlink_status(path, ec).type() == std::filesystem::file_type::not_found;
  if (missing && if_missing == IfMissing::refuse) {
    // Files are moved only by Rules the user has a file for, never by defaults they have not seen.
    problem(no_rules_file_text(path));
    return std::nullopt;
  }
  if (missing && if_missing == IfMissing::use_default_in_memory) {
    // A notice about the setup, not part of the result, so on stderr: stdout holds only the Plan or the list.
    err << "No rules file yet at " << printable(path.string())
        << "; using the default Rules. Run \"foldaway rules check\" to create it.\n";
    loaded = load_rules_text(default_rules_text(), "default rules", home);
  } else {
    if (if_missing == IfMissing::create_default) {
      try {
        if (ensure_default_rules_file(path)) {
          out << "Created a default rules file at " << printable(path.string()) << "\n";
        }
      } catch (const std::system_error& e) {
        problem(e.what());
        return std::nullopt;
      }
    }
    loaded = load_rules_file(path, home);
  }
  if (if_missing == IfMissing::create_default) {
    // `rules check` also looks at the disk, which Config never does: a destination at or below foldaway's own data
    // folder, by any spelling or link, is a mistake (a run would refuse every file for it).
    RealFilesystem filesystem;
    const std::filesystem::path data = data_folder(home);
    for (const Rule& rule : loaded.file.rules) {
      if (rule.destination.empty() || !at_or_below(filesystem, rule.destination, data)) continue;
      loaded.problems.push_back({rule.destination_line, rule.name,
                                 "the destination \"" + tilde_path(rule.destination, home) +
                                     "\" is in foldaway's own data folder (" + tilde_path(data, home) +
                                     "), where nothing may be moved"});
    }
    std::stable_sort(loaded.problems.begin(), loaded.problems.end(),
                     [](const Problem& a, const Problem& b) { return a.line < b.line; });
  }
  if (!loaded.ok()) {
    for (const Problem& p : loaded.problems) {
      std::string line = path.string();
      if (p.line > 0) line += ":" + std::to_string(p.line);
      line += ": ";
      if (!p.rule_name.empty()) line += "Rule \"" + p.rule_name + "\": ";
      problem(line + p.message);
    }
    problem(count(loaded.problems.size(), "problem", "problems") + " found in " + path.string());
    return std::nullopt;
  }
  return loaded;
}

// `rules check`: make sure a rules file exists, then report whether it is valid. Returns the exit status.
int rules_check(const std::filesystem::path& home, std::ostream& out, std::ostream& err) {
  std::optional<LoadResult> loaded = load_rules(home, IfMissing::create_default, out, err);
  if (!loaded) return 1;
  out << "Rules file " << printable(rules_file_path(home).string()) << " is valid: "
      << count(loaded->file.rules.size(), "Rule", "Rules") << "\n";
  for (const auto& source : loaded->file.sources) out << "Source folder: " << printable(source.string()) << "\n";
  return 0;
}

// The readiness check's wait: Planner::kSettleWait, unless a test hook shortens it.
std::chrono::seconds settle_wait(const Hooks& hooks) { return hooks.settle_wait.value_or(Planner::kSettleWait); }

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

// Takes foldaway's own data folder (the database and the lock file) out of the Source folders, whatever name or link
// the rules file reaches it by: moving the lock file would let a second Run start beside the first.
void leave_out_own_data_folder(RulesFile& rules, const std::filesystem::path& home, const Filesystem& filesystem,
                               std::ostream& err) {
  const std::optional<FolderIdentity> own = filesystem.folder_identity(data_folder(home));
  if (!own) return;
  std::erase_if(rules.sources, [&](const std::filesystem::path& source) {
    if (filesystem.folder_identity(source) != own) return false;
    err << "Source folder " << display_path(source, home)
        << " is foldaway's own data folder, so it is never tidied.\n";
    return true;
  });
}

// The Plan a Run would make now, for the commands that only look (the dry run and `why`): the same Rules (the
// enabled Learned rules after the hand-written ones), the same holds for Moves that need review and for the Backlog,
// and the same reserved data folder. Never makes a database, takes no Lock and runs no recovery. A database that cannot be read does not
// stop it: the Plan is made without the holds and the Learned rules, with a warning naming who (as in "the dry run").
Plan preview_plan(const std::filesystem::path& home, RulesFile& rules, const Filesystem& filesystem, const Clock& clock,
                  const Hooks& hooks, const std::string& who, std::ostream& err) {
  leave_out_own_data_folder(rules, home, filesystem, err);
  Planner planner(filesystem, clock, settle_wait(hooks));
  planner.reserve_folder(data_folder(home));
  const auto cannot_read = [&](const std::exception& e) {
    err << "foldaway: " << printable(e.what()) << "; " << who
        << " cannot tell which files a Move needing review or the Backlog holds back, so it may show them moving, "
           "and it leaves out any Learned rules.\n";
  };
  try {
    if (const std::optional<UnlockedSession> session = UnlockedSession::open(home)) {
      Database& database = session->database();
      hold_files_needing_review(database, planner);
      append_learned_rules(database, rules);
      if (const auto cutoff = database.backlog_cutoff()) planner.leave_backlog_before(*cutoff);
    }
  } catch (const SessionError& e) {
    cannot_read(e);
  } catch (const DatabaseError& e) {
    cannot_read(e);
  }
  return planner.plan(rules);
}

// `run --dry-run`: print the Plan. Changes no file and records nothing; a dry run is not a Run.
int dry_run(const std::filesystem::path& home, const Hooks& hooks, std::ostream& out, std::ostream& err) {
  std::optional<LoadResult> loaded = load_rules(home, IfMissing::use_default_in_memory, out, err);
  if (!loaded) return 1;
  RealFilesystem filesystem;
  SystemClock clock;
  const Plan plan = preview_plan(home, loaded->file, filesystem, clock, hooks, "the dry run", err);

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
  std::optional<LoadResult> loaded;
  if (!scheduled) {
    loaded = load_rules(home, IfMissing::refuse, out, err);
    if (!loaded) return 1;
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
  Database* const database = &session->database();
  // A timer Run opens the database before reading the rules file, so a rules file it cannot use is saved as the last
  // error and `status` can say why the timer did nothing (nobody reads the timer's own output). Once it is in the
  // record the timer's run exits 0, as for every other problem already recorded; 1 only if it could not be saved.
  if (scheduled) {
    std::vector<std::string> problems;
    loaded = load_rules(home, IfMissing::refuse, out, err, &problems);
    if (!loaded) return update_last_error(*database, problems, clock.now(), err) ? 0 : 1;
  }
  leave_out_own_data_folder(loaded->file, home, filesystem, err);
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
      ask_backlog_again(*database, std::cin, out);
    } catch (const DatabaseError& e) {
      err << "foldaway: " << printable(e.what()) << "; nothing was moved.\n";
      return 1;
    }
  }
  Planner planner(filesystem, clock, settle_wait(hooks));
  planner.reserve_folder(data_folder(home));
  // A file at a path of a Move that needs review (one recovery just flagged too) is left alone until a person looks,
  // and a file in the Backlog for good. The Learned rules come after the hand-written Rules, so they lose every tie.
  try {
    hold_files_needing_review(*database, planner);
    append_learned_rules(*database, loaded->file);
    if (const auto cutoff = database->backlog_cutoff()) planner.leave_backlog_before(*cutoff);
  } catch (const DatabaseError& e) {
    err << "foldaway: " << printable(e.what()) << "; nothing was moved.\n";
    update_last_error(*database, {std::string(e.what()) + "; nothing was moved."}, clock.now(), err);
    return 1;
  }
  const Plan plan = planner.plan(loaded->file);
  RunOutcome outcome;
  try {
    outcome = Mover(filesystem, clock, planner, *database).carry_out(plan, loaded->file);
  } catch (const DatabaseError& e) {
    // Only the intent record can fail this way, before any file is touched. A Source folder that could not be read
    // is still reported, and saved as the last error if the database takes it.
    err << "foldaway: " << printable(e.what()) << "; nothing was moved.\n";
    std::vector<std::string> lines = source_problem_lines(plan, home);
    lines.push_back(std::string(e.what()) + "; nothing was moved.");
    update_last_error(*database, lines, clock.now(), err);
    report_source_problems(plan, home, err);
    return 1;
  }
  // The last error: what this Run could not read, and a record it could not finish. A Run that read every Source
  // folder and recorded everything clears it, so `status` never shows an error that is over.
  std::vector<std::string> error_lines = source_problem_lines(plan, home);
  if (!outcome.database_error.empty()) {
    error_lines.push_back("stopped because the record could not be saved: " + outcome.database_error);
  }
  const bool last_error_saved = update_last_error(*database, error_lines, clock.now(), err);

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
  std::optional<LoadResult> loaded = load_rules(home, IfMissing::create_default, out, err);
  if (!loaded) return 1;
  try {
    session->open_record();
  } catch (const SessionError& e) {
    err << session_error_line(e, home) << "\n";
    return 1;
  }
  Database* const database = &session->database();

  // The summary shows every file the rules would move now, the Backlog included: the question is about them.
  leave_out_own_data_folder(loaded->file, home, filesystem, err);
  Planner planner(filesystem, clock, settle_wait(hooks));
  planner.reserve_folder(data_folder(home));
  // A Source folder that could not be read is reported (its files are not in the summary) and makes the exit status
  // 1, as for a dry run; the question is still asked, about the folders that were read.
  bool source_problems = false;
  try {
    hold_files_needing_review(*database, planner);
    append_learned_rules(*database, loaded->file);  // the summary shows what a Run would do, Learned rules included
    const Plan plan = planner.plan(loaded->file);
    print_plan_summary(plan, home, out);
    source_problems = report_source_problems(plan, home, err);
    ask_backlog_at_start(*database, plan.planned_at, std::cin, out);
  } catch (const DatabaseError& e) {
    err << "foldaway: " << printable(e.what()) << "\n";
    return 1;
  }
  session.reset();
  print_timer_advice(out);
  return source_problems ? 1 : 0;
}

// `log [--full]`: every Receipt, newest first. Moves no file and makes no database when there is none yet; the one
// write it can make is bringing an older database's schema up to date, as every command that opens it does.
int log(const std::filesystem::path& home, bool full, std::ostream& out, std::ostream& err) {
  std::vector<RunRecord> runs;
  try {
    if (const std::optional<UnlockedSession> session = UnlockedSession::open(home)) {
      runs = session->database().runs_newest_first();
    }
  } catch (const SessionError& e) {
    err << "foldaway: " << printable(e.what()) << "\n";
    return 1;
  } catch (const DatabaseError& e) {
    err << "foldaway: " << printable(e.what()) << "\n";
    return 1;
  }
  if (runs.empty()) {
    out << "No Receipts yet: no Run has moved a file.\n";
    return 0;
  }
  for (std::size_t i = 0; i < runs.size(); ++i) {
    if (i > 0) out << "\n";
    print_receipt(runs[i], home, full, out);
  }
  return 0;
}

// `unsorted`: list the Unsorted files, the plain files no Rule matches. Folders and links are not files to sort,
// so they are not listed. Reads only. The list is for people, not scripts: paths are shortened with "~" and escaped
// (see printable), so a line is not a path a script can use as it is.
int unsorted(const std::filesystem::path& home, std::ostream& out, std::ostream& err) {
  std::optional<LoadResult> loaded = load_rules(home, IfMissing::use_default_in_memory, out, err);
  if (!loaded) return 1;
  RealFilesystem filesystem;
  SystemClock clock;
  // Only which Rule matches matters here, so the Plan skips dates, destinations and the readiness wait.
  leave_out_own_data_folder(loaded->file, home, filesystem, err);
  // A file a Learned rule matches is not unsorted. A database that cannot be read leaves them out, with a warning.
  const auto cannot_read = [&](const std::exception& e) {
    err << "foldaway: " << printable(e.what()) << "; the list leaves out any Learned rules.\n";
  };
  try {
    if (const std::optional<UnlockedSession> session = UnlockedSession::open(home)) {
      append_learned_rules(session->database(), loaded->file);
    }
  } catch (const SessionError& e) {
    cannot_read(e);
  } catch (const DatabaseError& e) {
    cannot_read(e);
  }
  const Plan plan = Planner(filesystem, clock).plan(loaded->file, PlanDepth::match_only);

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
  learned->callback([&] { status = rules_learned_command(home, learned_switch, out, err); });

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
  log_command->callback([&] { status = log(home, full, out, err); });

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
    std::optional<LoadResult> loaded = load_rules(home, IfMissing::refuse, out, err);
    if (!loaded) {
      status = 1;
      return;
    }
    RealFilesystem filesystem;
    leave_out_own_data_folder(loaded->file, home, filesystem, err);
    const std::unique_ptr<Filesystem> command_disk = command_filesystem(hooks);
    status = fix_command(home, loaded->file, fix_file, *command_disk, std::cin, out, err);
  });

  std::string why_target;
  CLI::App* why = app.add_subcommand("why", "Say which Rule moved a file, or why it was left alone");
  why->add_option("file", why_target, "A path, or just a file name, current or from before foldaway moved it")
      ->required();
  why->callback([&] {
    std::optional<LoadResult> loaded = load_rules(home, IfMissing::use_default_in_memory, out, err);
    if (!loaded) {
      status = 1;
      return;
    }
    RealFilesystem filesystem;
    SystemClock clock;
    const Plan plan = preview_plan(home, loaded->file, filesystem, clock, hooks, "\"foldaway why\"", err);
    status = why_command(home, plan, loaded->file, why_target, out, err);
  });

  app.add_subcommand("status", "Say whether foldaway is working: the timer, the last Run, the last error and "
                               "what needs review")
      ->callback([&] { status = status_command(home, hooks.launchctl.value_or(kLaunchctlProgram), out, err); });

  CLI::App* review = app.add_subcommand("review", "Close a Move that needs review");
  review->require_subcommand(1);
  std::int64_t review_move = 0;
  CLI::App* resolve = review->add_subcommand(
      "resolve", "Mark a Move that needs review resolved, once you have looked; never touches a file");
  resolve->add_option("id", review_move, "The Move's number, as \"foldaway log\" shows it")->required();
  resolve->callback([&] { status = review_resolve_command(home, review_move, out, err); });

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
