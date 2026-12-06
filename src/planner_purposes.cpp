// The Planner asked for a Plan by purpose: today's deliberate differences between a Run, a preview, `start`'s setup
// summary and `unsorted`, in one place, so no command configures the Planner step by step.
#include <optional>
#include <string>

#include "database.hpp"
#include "hooks.hpp"
#include "paths.hpp"
#include "planner.hpp"
#include "review_command.hpp"
#include "rules.hpp"
#include "session.hpp"

namespace foldaway {
namespace {

// The readiness check's wait: Planner::kSettleWait, unless a test hook shortens it.
std::chrono::seconds settle_wait(const Hooks& hooks) { return hooks.settle_wait.value_or(Planner::kSettleWait); }

// Every path of a needs-review Move not yet resolved, so a file there is left alone as "needs review" until a person
// resolves it. Until ticket 25 the Record is the Session's raw database. Throws DatabaseError.
void hold_files_needing_review(Database& database, Planner& planner) {
  for (const ReviewHold& hold : database.paths_needing_review()) {
    planner.hold_for_review(hold.path, review_resolve_hint(hold.move_id));
  }
}

// What a Run and a preview take from the Record, in this order, each applied as soon as it is read (so a read that
// fails part way leaves what came before it in place): the holds, the Learned rules, and (when wanted) the Backlog
// cutoff. Throws DatabaseError.
void take_from_record(Database& database, Planner& planner, Rules& rules, bool hold_backlog) {
  hold_files_needing_review(database, planner);
  rules.add_learned_rules(database);  // after the rules file's own, so they lose every tie
  if (!hold_backlog) return;
  if (const auto cutoff = database.backlog_cutoff()) planner.leave_backlog_before(*cutoff);
}

}  // namespace

Planner Planner::for_folder_check(const Filesystem& filesystem, const Clock& clock, const std::filesystem::path& home) {
  Planner planner(filesystem, clock);
  planner.reserve_folder(data_folder(home));
  return planner;
}

RunPlan Planner::for_run(const LockedSession& session, Rules& rules, const Hooks& hooks) {
  Planner planner(session.filesystem(), session.clock(), settle_wait(hooks));
  planner.reserve_folder(data_folder(session.home()));
  take_from_record(session.database(), planner, rules, true);
  Plan plan = planner.plan(rules.file());
  return RunPlan{std::move(planner), std::move(plan)};
}

PreviewPlan Planner::preview(const std::filesystem::path& home, Rules& rules, const Filesystem& filesystem,
                             const Clock& clock, const Hooks& hooks, const std::string& who) {
  Planner planner(filesystem, clock, settle_wait(hooks));
  planner.reserve_folder(data_folder(home));
  PreviewPlan preview;
  const auto cannot_read = [&](const std::exception& e) {
    preview.warning = std::string(e.what()) + "; " + who +
                      " cannot tell which files a Move needing review or the Backlog holds back, so it may show "
                      "them moving, and it leaves out any Learned rules.";
  };
  try {
    if (const std::optional<UnlockedSession> session = UnlockedSession::open(home)) {
      take_from_record(session->database(), planner, rules, true);
    }
  } catch (const SessionError& e) {
    cannot_read(e);
  } catch (const DatabaseError& e) {
    cannot_read(e);
  }
  preview.plan = planner.plan(rules.file());
  return preview;
}

Plan Planner::setup_summary(const LockedSession& session, Rules& rules, const Hooks& hooks) {
  Planner planner(session.filesystem(), session.clock(), settle_wait(hooks));
  planner.reserve_folder(data_folder(session.home()));
  take_from_record(session.database(), planner, rules, false);
  return planner.plan(rules.file());
}

Plan Planner::match_only(const RulesFile& rules, const Filesystem& filesystem, const Clock& clock) {
  return Planner(filesystem, clock).plan(rules, PlanDepth::match_only);
}

}  // namespace foldaway
