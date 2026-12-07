#include "tidying.hpp"

#include <algorithm>
#include <map>
#include <system_error>
#include <utility>

#include "database.hpp"
#include "paths.hpp"
#include "run_safety.hpp"

namespace foldaway {

std::size_t RunReport::moved() const {
  return static_cast<std::size_t>(std::count_if(items.begin(), items.end(), [](const RunItem& item) {
    return item.result == RunItem::Result::moved;
  }));
}

std::size_t RunReport::needing_review() const {
  return static_cast<std::size_t>(std::count_if(items.begin(), items.end(), [](const RunItem& item) {
    return item.result == RunItem::Result::needs_review;
  }));
}

namespace tidying {
namespace {

// Whether nothing at all is at this path: not a file, folder or link (even a broken one), and no error looking.
bool nothing_at(const std::filesystem::path& path) {
  std::error_code error;
  return std::filesystem::symlink_status(path, error).type() == std::filesystem::file_type::not_found;
}

// Every item of the Plan, in Plan order, with what became of it: moved, needs review, left alone (by the Plan, or by
// the last check) or not tried (the Run stopped first).
std::vector<RunItem> items_of(const Plan& plan, const RunOutcome& outcome) {
  std::map<const Decision*, const MoveOutcome*> by_decision;
  for (const MoveOutcome& m : outcome.moves) by_decision[m.decision] = &m;
  std::vector<RunItem> items;
  for (const Decision& d : plan.decisions) {
    RunItem item;
    item.source_folder = d.source_folder;
    item.source = d.source;
    item.rule_name = d.rule_name;
    const auto it = by_decision.find(&d);
    const MoveOutcome* m = it == by_decision.end() ? nullptr : it->second;
    if (m && m->moved()) {
      item.result = RunItem::Result::moved;
      item.destination = m->destination;
    } else if (m && m->needs_review) {
      item.result = RunItem::Result::needs_review;
      item.destination = m->destination;
      item.detail = m->detail;
      item.move_id = m->move_id;
    } else if (m && m->skip) {
      item.skip = m->skip;
      item.detail = m->detail;
    } else if (d.skip) {
      item.skip = d.skip;
      item.detail = d.detail;
    } else {
      item.result = RunItem::Result::not_tried;
    }
    items.push_back(std::move(item));
  }
  return items;
}

}  // namespace

bool OpenRun::save_last_error(const std::vector<std::string>& lines) {
  try {
    session_->record().save_last_error(lines, session_->clock().now());
  } catch (const DatabaseError& e) {
    report_.last_error_not_saved = e.what();
    return false;
  }
  return true;
}

std::variant<OpenRun, RunReport> begin_run(const std::filesystem::path& home, bool scheduled, Filesystem& filesystem,
                                           const Clock& clock, const Hooks& hooks) {
  RunReport report;
  report.scheduled = scheduled;
  // A timer Run takes the Lock before reading the rules file, so if another command is at work it exits quietly
  // whatever state the rules file is in meanwhile (the other command may be `start` rewriting it). A manual Run
  // reads the rules first, so a missing rules file makes nothing on disk.
  std::optional<Rules> rules;
  if (!scheduled) {
    Rules read = Rules::read(home, RulesPurpose::run);
    report.notices = read.notices();
    if (!read.usable()) {
      report.ended = RunReport::Ended::rules_unusable;
      report.rules_problems = read.problems();
      return report;
    }
    rules.emplace(std::move(read));
  }
  // A timer Run before setup ever ran (no rules file and no data folder) has no Rules to tidy by and no record to save
  // that in, so it makes nothing at all. Checked before the Lock, which lives in the data folder: with no data folder,
  // no other command can be holding it. Anything else there (even a link or a path that cannot be looked at) counts
  // as set up, so the Run goes on and reports it. Once the data folder exists, a missing rules file is saved as the
  // last error below.
  if (scheduled && nothing_at(rules_file_path(home)) && nothing_at(data_folder(home))) {
    report.ended = RunReport::Ended::before_setup;
    return report;
  }

  std::optional<LockedSession> session;
  try {
    auto taken = LockedSession::take(home, LockedSession::IfNoRecord::create,
                                     scheduled ? LockedSession::WhenHeld::give_up_quietly
                                               : LockedSession::WhenHeld::refuse,
                                     filesystem, clock);
    if (std::holds_alternative<LockedSession::NotOpened>(taken)) {
      report.ended = RunReport::Ended::lock_held;
      return report;
    }
    session.emplace(std::move(std::get<LockedSession>(taken)));
    session->open_record();
  } catch (const SessionError& e) {
    report.ended = RunReport::Ended::session_failed;
    report.session_error = e;
    return report;
  }
  // A timer Run opens the database before reading the rules file, so a rules file it cannot use is saved as the last
  // error and `status` can say why the timer did nothing (nobody reads the timer's own output).
  if (scheduled) {
    Rules timer_rules = Rules::read(home, RulesPurpose::run);
    if (!timer_rules.usable()) {
      report.ended = RunReport::Ended::rules_unusable;
      report.rules_problems = timer_rules.problems();
      try {
        session->record().save_last_error(timer_rules.problems(), clock.now());
      } catch (const DatabaseError& e) {
        report.last_error_not_saved = e.what();
      }
      return report;
    }
    rules.emplace(std::move(timer_rules));
  }
  for (RulesNotice& notice : rules->leave_out_own_data_folder(filesystem)) report.notices.push_back(notice);
  // Any Run that stopped part way is settled before this one plans anything, so a file it left where it was is
  // planned again, and one it moved is not.
  try {
    report.recovery = session->recover();
  } catch (const SessionError& e) {
    report.ended = RunReport::Ended::session_failed;
    report.session_error = e;
    return report;
  }
  return OpenRun(std::move(*session), std::move(*rules), hooks, std::move(report));
}

RunReport OpenRun::question_failed(const std::string& words) && {
  report_.ended = RunReport::Ended::question_failed;
  report_.database_error = words;
  session_.reset();
  return std::move(report_);
}

RunReport OpenRun::finish() && {
  const std::filesystem::path home = session_->home();
  // A file at a path of a Move that needs review (one Recovery just flagged too) is left alone until a person looks,
  // and a file in the Backlog for good. The Learned rules come after the hand-written Rules, so they lose every tie.
  std::optional<RunPlan> run_plan;
  try {
    run_plan.emplace(Planner::for_run(*session_, rules_, hooks_));
  } catch (const DatabaseError& e) {
    report_.ended = RunReport::Ended::record_unreadable;
    report_.database_error = e.what();
    save_last_error({std::string(e.what()) + "; nothing was moved."});
    session_.reset();
    return std::move(report_);
  }
  const Plan& plan = run_plan->plan;
  RunOutcome outcome;
  try {
    outcome = session_->mover().carry_out(*run_plan);
  } catch (const DatabaseError& e) {
    // Only the intent record can fail this way, before any file is touched. A Source folder that could not be read
    // is still reported, and saved as the last error if the database takes it.
    report_.ended = RunReport::Ended::intent_not_saved;
    report_.database_error = e.what();
    std::vector<std::string> lines = source_problem_lines(plan, home);
    lines.push_back(std::string(e.what()) + "; nothing was moved.");
    save_last_error(lines);
    report_.source_problems = plan.problems;
    session_.reset();
    return std::move(report_);
  }
  // The last error: what this Run could not read, and a record it could not finish. A Run that read every Source
  // folder and recorded everything clears it, so `status` never shows an error that is over.
  std::vector<std::string> error_lines = source_problem_lines(plan, home);
  if (!outcome.database_error.empty()) {
    error_lines.push_back("stopped because the record could not be saved: " + outcome.database_error);
  }
  save_last_error(error_lines);
  report_.items = items_of(plan, outcome);
  report_.source_problems = plan.problems;
  report_.run_id = outcome.run_id;
  report_.record_error = outcome.database_error;
  // Every Move is recorded, so the Lock is let go: whatever the caller does next (a banner) never turns a Run away.
  session_.reset();
  return std::move(report_);
}

RunReport run(const std::filesystem::path& home, bool scheduled, Filesystem& filesystem, const Clock& clock,
              const Hooks& hooks) {
  std::variant<OpenRun, RunReport> begun = begin_run(home, scheduled, filesystem, clock, hooks);
  if (RunReport* ended = std::get_if<RunReport>(&begun)) return std::move(*ended);
  return std::move(std::get<OpenRun>(begun)).finish();
}

UndoReport undo(const std::filesystem::path& home, std::optional<std::int64_t> run, Filesystem& filesystem,
                const Clock& clock) {
  UndoReport report;
  report.asked = run;
  std::optional<LockedSession> session;
  try {
    // A Run that stopped part way is settled first, so a file it did move can be put back.
    auto opened = LockedSession::open(home, LockedSession::IfNoRecord::open_only_if_exists,
                                      LockedSession::WhenHeld::refuse, filesystem, clock);
    if (std::holds_alternative<LockedSession::NotOpened>(opened)) {
      report.ended = UndoReport::Ended::no_such_run;
      return report;
    }
    session.emplace(std::move(std::get<LockedSession>(opened)));
  } catch (const SessionError& e) {
    report.ended = UndoReport::Ended::session_failed;
    report.session_error = e;
    return report;
  }
  report.recovery = session->recovery();
  UndoOutcome outcome;
  try {
    outcome = session->mover().undo(run);
  } catch (const DatabaseError& e) {
    // Only reading the record or saving the intent record can fail this way, before any file is touched.
    report.ended = UndoReport::Ended::not_started;
    report.database_error = e.what();
    return report;
  }
  report.undoing = outcome.undoing;
  switch (outcome.kind) {
    case UndoOutcome::Kind::no_such_run: report.ended = UndoReport::Ended::no_such_run; return report;
    case UndoOutcome::Kind::is_an_undo: report.ended = UndoReport::Ended::is_an_undo; return report;
    case UndoOutcome::Kind::nothing_left: report.ended = UndoReport::Ended::nothing_left; return report;
    case UndoOutcome::Kind::tried: break;
  }
  report.ended = UndoReport::Ended::tried;
  report.run_id = outcome.run_id;
  report.moves = std::move(outcome.moves);
  report.unsettled = std::move(outcome.unsettled);
  report.record_error = std::move(outcome.database_error);
  // Undo reverses file moves, never rules: a Learned rule the undone fix Run added stays, and the report says so.
  try {
    for (LearnedRule& rule : session->record().learned_rules_added_by(report.undoing)) {
      if (rule.enabled) report.learned_rules_kept.push_back(std::move(rule));
    }
  } catch (const DatabaseError& e) {
    report.learned_rules_unreadable = e.what();
  }
  return report;
}

}  // namespace tidying

std::size_t UndoReport::moved_back() const {
  return static_cast<std::size_t>(
      std::count_if(moves.begin(), moves.end(), [](const UndoMoveOutcome& m) { return m.done; }));
}

std::size_t UndoReport::left() const { return moves.size() - moved_back() + unsettled.size(); }

}  // namespace foldaway
