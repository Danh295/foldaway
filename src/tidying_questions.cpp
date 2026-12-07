// Tidying's questions (spec-core-reshape.md, Questions): `start` and `run --backlog` as a look and an answer on the
// same open locked Session. The CLI asks between the two (prompt.hpp); nothing here reads the terminal.
#include <utility>

#include "database.hpp"
#include "planner.hpp"
#include "rules.hpp"
#include "tidying.hpp"

namespace foldaway {
namespace tidying {

std::variant<StartQuestion, StartReport> look_start(const std::filesystem::path& home, Filesystem& filesystem,
                                                    const Clock& clock, const Hooks& hooks) {
  StartReport report;
  // The Lock is taken before the rules file is made, and held until the answer is saved.
  std::optional<LockedSession> session;
  try {
    auto taken = LockedSession::take(home, LockedSession::IfNoRecord::create, LockedSession::WhenHeld::refuse,
                                     filesystem, clock);
    session.emplace(std::move(std::get<LockedSession>(taken)));
  } catch (const SessionError& e) {
    report.ended = StartReport::Ended::session_failed;
    report.session_error = e;
    return report;
  }
  Rules rules = Rules::read(home, RulesPurpose::setup);
  report.rules_notices = rules.notices();
  report.rules_problems = rules.problems();
  if (!rules.usable()) {
    report.ended = StartReport::Ended::rules_unusable;
    return report;
  }
  // No Recovery: setup moves no file, so it leaves any Run that stopped part way for the next Run to settle.
  try {
    session->open_record();
  } catch (const SessionError& e) {
    report.ended = StartReport::Ended::session_failed;
    report.session_error = e;
    return report;
  }
  // The summary shows every file the rules would move now, the Backlog included: the question is about them.
  report.left_out = rules.leave_out_own_data_folder(filesystem);
  try {
    // What a Run would do, Learned rules included, but the Backlog shown, not held back.
    report.plan = Planner::setup_summary(*session, rules, hooks);
  } catch (const DatabaseError& e) {
    report.ended = StartReport::Ended::record_unreadable;
    report.database_error = e.what();
    return report;
  }
  return StartQuestion(std::move(*session), std::move(report));
}

StartReport StartQuestion::answer(bool tidy) && {
  try {
    if (tidy) {
      session_->record().clear_backlog_cutoff();
    } else {
      session_->record().keep_backlog_cutoff(report_.plan->planned_at);
    }
    report_.tidy_backlog = tidy;
  } catch (const DatabaseError& e) {
    report_.ended = StartReport::Ended::answer_not_saved;
    report_.database_error = e.what();
  }
  session_.reset();
  return std::move(report_);
}

std::variant<BacklogQuestion, RunReport> look_backlog(const std::filesystem::path& home, Filesystem& filesystem,
                                                      const Clock& clock, const Hooks& hooks) {
  std::variant<OpenRun, RunReport> begun = begin_run(home, false, filesystem, clock, hooks);
  if (RunReport* ended = std::get_if<RunReport>(&begun)) return std::move(*ended);
  OpenRun& run = std::get<OpenRun>(begun);
  std::optional<Database::Time> cutoff;
  try {
    cutoff = run.session_->record().backlog_cutoff();
  } catch (const DatabaseError& e) {
    return std::move(run).question_failed(e.what());
  }
  return BacklogQuestion(std::move(run), cutoff);
}

std::variant<OpenRun, RunReport> BacklogQuestion::answer(bool tidy) && {
  if (tidy && cutoff_) {
    try {
      run_.session_->record().clear_backlog_cutoff();
    } catch (const DatabaseError& e) {
      return std::move(run_).question_failed(e.what());
    }
  }
  return std::move(run_);
}

}  // namespace tidying
}  // namespace foldaway
