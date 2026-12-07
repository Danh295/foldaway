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

#include "db_reader.hpp"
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

}  // namespace
