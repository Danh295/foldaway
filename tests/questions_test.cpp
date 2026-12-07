// Tidying's questions, in-process: `start` and `run --backlog` are a look (which opens a locked Session and returns
// what the Backlog question needs) and an answer given to the same open Session. These tests answer Yes and No
// without a terminal and check the reports, the Lock and the Record. The exact text the CLI renders around the
// question, and the exit statuses, are proven by the binary tests (start_test).
#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "database.hpp"
#include "hooks.hpp"
#include "lock.hpp"
#include "paths.hpp"
#include "session.hpp"
#include "session_fixture.hpp"
#include "tidying.hpp"

namespace {
namespace fs = std::filesystem;
using foldaway::RunItem;
using foldaway::RunReport;
using foldaway::StartReport;
using foldaway::tidying::BacklogQuestion;
using foldaway::tidying::OpenRun;
using foldaway::tidying::StartQuestion;
using session_fixture::World;

const char* kPdfRules = R"(
[[rule]]
name = "PDFs"
destination = "~/Sorted"
extensions = ["pdf"]
)";

// Makes a file that arrived and last changed 30 days ago, so it is idle.
void idle_file(const fs::path& path) {
  fs::create_directories(path.parent_path());
  std::ofstream(path) << "x";
  const auto long_ago = std::chrono::system_clock::now() - std::chrono::hours(24 * 30);
  harness::set_file_dates(path, long_ago, long_ago);
}

// No readiness wait, so a test takes no real time.
foldaway::Hooks no_wait() {
  foldaway::Hooks hooks;
  hooks.settle_wait = std::chrono::seconds(0);
  return hooks;
}

// Whether another command could take the Lock now.
bool lock_is_free(const World& world) { return foldaway::Lock::try_take(world.home.lock_path()).has_value(); }

// The saved Backlog cutoff, read the way `status` reads it.
std::optional<foldaway::Database::Time> saved_cutoff(const World& world) {
  std::optional<foldaway::UnlockedSession> session = foldaway::UnlockedSession::open(world.home.root());
  if (!session) return std::nullopt;
  return session->record().backlog_cutoff();
}

std::variant<StartQuestion, StartReport> look_start(World& world) {
  return foldaway::tidying::look_start(world.home.root(), world.filesystem, world.clock, no_wait());
}

TEST(StartQuestion, TheLookMakesTheDefaultRulesFileAndReturnsTheSetupSummary) {
  World world;
  idle_file(world.home.downloads() / "report.pdf");

  auto looked = look_start(world);

  ASSERT_TRUE(std::holds_alternative<StartQuestion>(looked));
  const StartReport& report = std::get<StartQuestion>(looked).report();
  EXPECT_TRUE(fs::exists(foldaway::rules_file_path(world.home.root())));
  ASSERT_EQ(report.rules_notices.size(), 1u);
  EXPECT_EQ(report.rules_notices[0].kind, foldaway::RulesNotice::Kind::created_default_file);
  ASSERT_TRUE(report.plan.has_value());
  ASSERT_EQ(report.plan->decisions.size(), 1u);
  EXPECT_EQ(report.plan->decisions[0].source, world.home.downloads() / "report.pdf");
  EXPECT_TRUE(report.plan->decisions[0].moves());  // the Backlog is shown, not held back
}

TEST(StartQuestion, TheLockIsHeldFromTheLookUntilTheAnswerIsSaved) {
  World world;

  auto looked = look_start(world);
  ASSERT_TRUE(std::holds_alternative<StartQuestion>(looked));
  EXPECT_FALSE(lock_is_free(world));

  const StartReport report = std::move(std::get<StartQuestion>(looked)).answer(true);
  EXPECT_EQ(report.ended, StartReport::Ended::answered);
  EXPECT_TRUE(lock_is_free(world));
}

TEST(StartQuestion, NoSavesTheTimeTheSummaryWasMadeAsTheCutoff) {
  World world;
  world.home.write_rules(kPdfRules);

  auto looked = look_start(world);
  ASSERT_TRUE(std::holds_alternative<StartQuestion>(looked));
  const auto planned_at = std::get<StartQuestion>(looked).report().plan->planned_at;
  const StartReport report = std::move(std::get<StartQuestion>(looked)).answer(false);

  EXPECT_EQ(report.ended, StartReport::Ended::answered);
  EXPECT_FALSE(report.tidy_backlog);
  const auto cutoff = saved_cutoff(world);
  ASSERT_TRUE(cutoff.has_value());
  EXPECT_EQ(std::chrono::floor<std::chrono::seconds>(*cutoff), std::chrono::floor<std::chrono::seconds>(planned_at));
}

TEST(StartQuestion, YesClearsACutoffSavedBefore) {
  World world;
  world.home.write_rules(kPdfRules);
  auto first = look_start(world);
  ASSERT_TRUE(std::holds_alternative<StartQuestion>(first));
  (void)std::move(std::get<StartQuestion>(first)).answer(false);
  ASSERT_TRUE(saved_cutoff(world).has_value());

  auto second = look_start(world);
  ASSERT_TRUE(std::holds_alternative<StartQuestion>(second));
  const StartReport report = std::move(std::get<StartQuestion>(second)).answer(true);

  EXPECT_EQ(report.ended, StartReport::Ended::answered);
  EXPECT_TRUE(report.tidy_backlog);
  EXPECT_FALSE(saved_cutoff(world).has_value());
}

TEST(StartQuestion, ALockHeldElsewhereEndsSetupBeforeTheQuestionMakingNoRulesFile) {
  World world;
  fs::create_directories(world.home.lock_path().parent_path());
  std::optional<foldaway::Lock> held = foldaway::Lock::try_take(world.home.lock_path());
  ASSERT_TRUE(held);

  auto looked = look_start(world);

  ASSERT_TRUE(std::holds_alternative<StartReport>(looked));
  const StartReport& report = std::get<StartReport>(looked);
  EXPECT_EQ(report.ended, StartReport::Ended::session_failed);
  ASSERT_TRUE(report.session_error.has_value());
  EXPECT_EQ(report.session_error->kind(), foldaway::SessionError::Kind::lock_held);
  EXPECT_FALSE(fs::exists(foldaway::rules_file_path(world.home.root())));
}

// Leaves the Backlog alone, as a No at `start` would: report.pdf is in it.
void leave_backlog_alone(World& world) {
  world.home.write_rules(kPdfRules);
  idle_file(world.home.downloads() / "report.pdf");
  auto looked = look_start(world);
  ASSERT_TRUE(std::holds_alternative<StartQuestion>(looked));
  (void)std::move(std::get<StartQuestion>(looked)).answer(false);
}

std::variant<BacklogQuestion, RunReport> look_backlog(World& world) {
  return foldaway::tidying::look_backlog(world.home.root(), world.filesystem, world.clock, no_wait());
}

// Gives the answer and carries out the Run.
RunReport answer_and_run(BacklogQuestion question, bool tidy) {
  std::variant<OpenRun, RunReport> answered = std::move(question).answer(tidy);
  if (RunReport* ended = std::get_if<RunReport>(&answered)) return std::move(*ended);
  return std::move(std::get<OpenRun>(answered)).finish();
}

TEST(BacklogQuestion, TheLookReturnsTheSavedCutoff) {
  World world;
  leave_backlog_alone(world);

  auto looked = look_backlog(world);

  ASSERT_TRUE(std::holds_alternative<BacklogQuestion>(looked));
  EXPECT_EQ(std::get<BacklogQuestion>(looked).cutoff(), saved_cutoff(world));
  EXPECT_TRUE(std::get<BacklogQuestion>(looked).cutoff().has_value());
}

TEST(BacklogQuestion, YesClearsTheCutoffAndTidiesTheBacklogInThatRunUnderOneLock) {
  World world;
  leave_backlog_alone(world);

  auto looked = look_backlog(world);
  ASSERT_TRUE(std::holds_alternative<BacklogQuestion>(looked));
  EXPECT_FALSE(lock_is_free(world));
  std::variant<OpenRun, RunReport> answered = std::move(std::get<BacklogQuestion>(looked)).answer(true);
  ASSERT_TRUE(std::holds_alternative<OpenRun>(answered));
  EXPECT_FALSE(lock_is_free(world));  // the answer is saved, and the Run goes on under the same Lock
  EXPECT_FALSE(saved_cutoff(world).has_value());

  const RunReport report = std::move(std::get<OpenRun>(answered)).finish();
  EXPECT_EQ(report.ended, RunReport::Ended::carried_out);
  EXPECT_EQ(report.moved(), 1u);
  EXPECT_TRUE(fs::exists(world.home.root() / "Sorted" / "report.pdf"));
  EXPECT_TRUE(lock_is_free(world));
}

TEST(BacklogQuestion, NoKeepsTheCutoffAndTheRunLeavesTheBacklogAlone) {
  World world;
  leave_backlog_alone(world);
  const auto cutoff = saved_cutoff(world);

  auto looked = look_backlog(world);
  ASSERT_TRUE(std::holds_alternative<BacklogQuestion>(looked));
  const RunReport report = answer_and_run(std::move(std::get<BacklogQuestion>(looked)), false);

  EXPECT_EQ(report.ended, RunReport::Ended::carried_out);
  EXPECT_EQ(report.moved(), 0u);
  ASSERT_EQ(report.items.size(), 1u);
  EXPECT_EQ(report.items[0].skip, foldaway::SkipReason::backlog);
  EXPECT_EQ(saved_cutoff(world), cutoff);
  EXPECT_TRUE(fs::exists(world.home.downloads() / "report.pdf"));
}

TEST(BacklogQuestion, WithNoCutoffSavedThereIsNothingToAskAndTheRunTidiesAsUsual) {
  World world;
  world.home.write_rules(kPdfRules);
  idle_file(world.home.downloads() / "report.pdf");

  auto looked = look_backlog(world);
  ASSERT_TRUE(std::holds_alternative<BacklogQuestion>(looked));
  EXPECT_FALSE(std::get<BacklogQuestion>(looked).cutoff().has_value());
  const RunReport report = answer_and_run(std::move(std::get<BacklogQuestion>(looked)), false);

  EXPECT_EQ(report.moved(), 1u);
  EXPECT_FALSE(saved_cutoff(world).has_value());
}

}  // namespace
