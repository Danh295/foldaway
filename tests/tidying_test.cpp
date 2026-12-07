// Tidying's Run, in-process: `run` works in a locked Session in a temp home folder and returns a Run report; these
// tests check the report's values and the disk. The exact text the CLI renders, and the exit statuses, are proven by
// the binary tests (run_test, safety_test, receipt_test, recovery_test, start_test).
#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "database.hpp"
#include "db_reader.hpp"
#include "fault_filesystem.hpp"
#include "journal.hpp"
#include "filesystem.hpp"
#include "hooks.hpp"
#include "lock.hpp"
#include "session.hpp"
#include "session_fixture.hpp"
#include "tidying.hpp"

namespace {
namespace fs = std::filesystem;
using foldaway::RunItem;
using foldaway::RunReport;
using foldaway::Database;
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

RunReport run(World& world, bool scheduled, foldaway::Filesystem& filesystem) {
  return foldaway::tidying::run(world.home.root(), scheduled, filesystem, world.clock, no_wait());
}
RunReport run(World& world, bool scheduled = false) { return run(world, scheduled, world.filesystem); }

TEST(TidyingRun, ARunThatMovesReportsEachFileWhereItWent) {
  World world;
  world.home.write_rules(kPdfRules);
  idle_file(world.home.downloads() / "report.pdf");
  idle_file(world.home.downloads() / "notes.txt");

  const RunReport report = run(world);

  EXPECT_EQ(report.ended, RunReport::Ended::carried_out);
  ASSERT_EQ(report.items.size(), 2u);
  EXPECT_EQ(report.items[0].source, world.home.downloads() / "notes.txt");
  EXPECT_EQ(report.items[0].result, RunItem::Result::left_alone);
  EXPECT_EQ(report.items[0].skip, foldaway::SkipReason::no_matching_rule);
  EXPECT_EQ(report.items[1].result, RunItem::Result::moved);
  EXPECT_EQ(report.items[1].rule_name, "PDFs");
  EXPECT_EQ(report.items[1].destination, world.home.root() / "Sorted" / "report.pdf");
  EXPECT_EQ(report.moved(), 1u);
  EXPECT_TRUE(report.run_id.has_value());
  EXPECT_TRUE(report.record_error.empty());
  EXPECT_FALSE(report.last_error_not_saved);
  EXPECT_TRUE(fs::exists(world.home.root() / "Sorted" / "report.pdf"));
}

// The last error saved in the Record, line by line (empty: none).
std::vector<std::string> last_error(World& world) {
  const std::optional<foldaway::UnlockedSession> session = foldaway::UnlockedSession::open(world.home.root());
  if (!session) return {};
  const foldaway::StatusFacts facts = session->record().status();
  return facts.last_error ? facts.last_error->lines : std::vector<std::string>{};
}

TEST(TidyingRun, ARunThatMovesNothingSavesNoRun) {
  World world;
  world.home.write_rules(kPdfRules);
  std::ofstream(world.home.downloads() / "new.pdf") << "x";  // arrived just now: not idle yet

  const RunReport report = run(world);

  EXPECT_EQ(report.ended, RunReport::Ended::carried_out);
  ASSERT_EQ(report.items.size(), 1u);
  EXPECT_EQ(report.items[0].result, RunItem::Result::left_alone);
  EXPECT_EQ(report.items[0].skip, foldaway::SkipReason::not_idle_yet);
  EXPECT_EQ(report.moved(), 0u);
  EXPECT_FALSE(report.run_id.has_value());
  EXPECT_TRUE(fs::exists(world.home.downloads() / "new.pdf"));
}

TEST(TidyingRun, ATimerRunWithTheLockHeldGivesUpBeforeReadingTheRulesFile) {
  World world;
  world.home.write_rules("not a rules file [");
  idle_file(world.home.downloads() / "report.pdf");
  fs::create_directories(world.home.data_folder());
  std::optional<foldaway::Lock> held = foldaway::Lock::try_take(world.home.lock_path());
  ASSERT_TRUE(held);

  const RunReport report = run(world, /*scheduled=*/true);

  EXPECT_EQ(report.ended, RunReport::Ended::lock_held);
  EXPECT_TRUE(report.rules_problems.empty());  // the broken rules file was never read
  EXPECT_FALSE(fs::exists(world.home.database_path()));
  EXPECT_TRUE(fs::exists(world.home.downloads() / "report.pdf"));
}

TEST(TidyingRun, AManualRunWithTheLockHeldFailsBeforeAnythingIsTouched) {
  World world;
  world.home.write_rules(kPdfRules);
  fs::create_directories(world.home.data_folder());
  std::optional<foldaway::Lock> held = foldaway::Lock::try_take(world.home.lock_path());
  ASSERT_TRUE(held);

  const RunReport report = run(world);

  EXPECT_EQ(report.ended, RunReport::Ended::session_failed);
  ASSERT_TRUE(report.session_error);
  EXPECT_EQ(report.session_error->kind(), foldaway::SessionError::Kind::lock_held);
}

TEST(TidyingRun, ATimerRunBeforeSetupMakesNothing) {
  World world;

  const RunReport report = run(world, /*scheduled=*/true);

  EXPECT_EQ(report.ended, RunReport::Ended::before_setup);
  EXPECT_FALSE(fs::exists(world.home.data_folder()));
}

TEST(TidyingRun, AManualRunWithNoRulesFileRefusesAndMakesNothing) {
  World world;

  const RunReport report = run(world);

  EXPECT_EQ(report.ended, RunReport::Ended::rules_unusable);
  ASSERT_EQ(report.rules_problems.size(), 1u);
  EXPECT_NE(report.rules_problems[0].find("No rules file yet at "), std::string::npos) << report.rules_problems[0];
  EXPECT_FALSE(fs::exists(world.home.data_folder()));
}

TEST(TidyingRun, ATimerRunSavesAnUnusableRulesFileAsTheLastError) {
  World world;
  fs::create_directories(world.home.data_folder());  // set up once, then the rules file went away

  const RunReport report = run(world, /*scheduled=*/true);

  EXPECT_EQ(report.ended, RunReport::Ended::rules_unusable);
  EXPECT_FALSE(report.last_error_not_saved);
  EXPECT_EQ(last_error(world), report.rules_problems);
}

TEST(TidyingRun, ASourceFolderThatCannotBeReadIsReportedAndSavedAsTheLastError) {
  World world;
  world.home.write_rules(kPdfRules);
  foldaway::FaultSettings denied;
  denied.denied_folder = world.home.downloads();
  foldaway::FaultFilesystem filesystem{denied};

  const RunReport report = run(world, false, filesystem);

  EXPECT_EQ(report.ended, RunReport::Ended::carried_out);
  ASSERT_EQ(report.source_problems.size(), 1u);
  EXPECT_EQ(report.source_problems[0].folder, world.home.downloads());
  ASSERT_EQ(last_error(world).size(), 1u);
  EXPECT_NE(last_error(world)[0].find("cannot be read"), std::string::npos) << last_error(world)[0];
}

TEST(TidyingRun, RecoveryRunsFirstAndItsOutcomeIsInTheReport) {
  World world;
  world.home.write_rules(kPdfRules);
  idle_file(world.home.downloads() / "report.pdf");
  {
    // A Run that stopped part way: its Move saved as planned, the file never moved.
    fs::create_directories(world.home.data_folder());
    Database database(world.home.database_path());
    foldaway::PlannedMove move;
    move.original = world.home.downloads() / "report.pdf";
    move.destination = world.home.root() / "Sorted" / "report.pdf";
    move.rule_name = "PDFs";
    move.identity = foldaway::RealFilesystem().file_state(move.original).value();
    std::vector<std::int64_t> ids;
    database.start_run(foldaway::RunKind::sort, std::chrono::system_clock::now(), {move}, ids);
  }

  const RunReport report = run(world);

  ASSERT_EQ(report.recovery.moves.size(), 1u);
  EXPECT_EQ(report.recovery.moves[0].found, foldaway::RecoveredMove::Found::not_moved);
  EXPECT_FALSE(report.recovery.any_needs_review());
  EXPECT_EQ(report.moved(), 1u);  // left where it was, so planned again and moved
}

// The real disk, with a step just before each rename.
class SteeredFilesystem final : public foldaway::Filesystem {
 public:
  std::function<void()> before_rename;
  int renames = 0;

  foldaway::FolderListing list_folder(const fs::path& folder) const override { return real_.list_folder(folder); }
  bool exists(const fs::path& path) const override { return real_.exists(path); }
  std::optional<std::uint64_t> disk_of(const fs::path& path) const override { return real_.disk_of(path); }
  std::optional<foldaway::FolderIdentity> folder_identity(const fs::path& path) const override {
    return real_.folder_identity(path);
  }
  bool blocked_by_file(const fs::path& path) const override { return real_.blocked_by_file(path); }
  std::optional<foldaway::FileState> file_state(const fs::path& path) const override { return real_.file_state(path); }
  std::optional<foldaway::FileDates> file_dates(const fs::path& path) const override { return real_.file_dates(path); }
  fs::path resolved_path(const fs::path& path) const override { return real_.resolved_path(path); }
  std::error_code destination_error(const fs::path& path) const override { return real_.destination_error(path); }
  std::error_code create_folders(const fs::path& folder, std::vector<fs::path>& made) override {
    return real_.create_folders(folder, made);
  }
  std::error_code rename_exclusive(const fs::path& from, const fs::path& to) override {
    ++renames;
    if (before_rename) before_rename();
    return real_.rename_exclusive(from, to);
  }

 private:
  foldaway::RealFilesystem real_;
};

TEST(TidyingRun, ARecordThatStopsPartWayReportsWhatMovedAndWhatWasNotTried) {
  World world;
  world.home.write_rules(kPdfRules);
  idle_file(world.home.downloads() / "a.pdf");
  idle_file(world.home.downloads() / "b.pdf");
  SteeredFilesystem filesystem;
  // Just before the first rename, the Moves table goes away, so marking that Move done fails.
  filesystem.before_rename = [&] {
    if (filesystem.renames == 1) harness::execute(world.home.database_path(), "DROP TABLE moves");
  };

  const RunReport report = run(world, false, filesystem);

  EXPECT_EQ(report.ended, RunReport::Ended::carried_out);
  EXPECT_FALSE(report.record_error.empty());
  ASSERT_EQ(report.items.size(), 2u);
  EXPECT_EQ(report.items[0].result, RunItem::Result::moved);
  EXPECT_EQ(report.items[1].result, RunItem::Result::not_tried);
  EXPECT_EQ(report.items[1].rule_name, "PDFs");
  EXPECT_TRUE(fs::exists(world.home.root() / "Sorted" / "a.pdf"));
  EXPECT_TRUE(fs::exists(world.home.downloads() / "b.pdf"));
  EXPECT_FALSE(report.last_error_not_saved);  // saved, saying the record stopped (status cannot read it back here)
}

}  // namespace
