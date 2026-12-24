// The TUI's refresh, by the real command groups on a temp home folder with a real Record.
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

#include "database.hpp"
#include "session_fixture.hpp"
#include "tui_refresh.hpp"
#include "tui_screen.hpp"

namespace {
namespace fs = std::filesystem;
using foldaway::tui::RefreshResult;
using session_fixture::World;

constexpr const char* kLoaded = "/usr/bin/true";  // a stand-in for launchctl: exits 0, the timer is loaded

// The real Run a user would have: a rules file, one idle file, `foldaway run`.
void run_that_moves(World& world, const std::string& name) {
  world.home.write_rules("sources = [\"~/Downloads\"]\nidle_hours = 0\n\n[[rule]]\nname = \"Papers\"\n"
                         "extensions = [\"pdf\"]\ndestination = \"~/Documents\"\n");
  fs::create_directories(world.home.root() / "Documents");
  std::ofstream(world.home.downloads() / name) << "x";
  const harness::Result result = world.home.run({"run"});
  ASSERT_EQ(result.exit_status, 0) << result.out << result.err;
}

TEST(TuiRefreshLooks, ARealRunIsOnTheScreen) {
  World world;
  run_that_moves(world, "paper.pdf");

  RefreshResult result = foldaway::tui::refresh(world.home.root(), kLoaded);
  ASSERT_TRUE(result.reports) << result.error;
  tui_screen::Tui tui(world.home.root());
  tui.loads(*result.reports);

  EXPECT_TRUE(tui.shows("Last Run: Run 1, sort")) << tui.screen();
  tui.press("2");
  EXPECT_TRUE(tui.shows("~/Downloads/paper.pdf -> ~/Documents/paper.pdf")) << tui.screen();
}

TEST(TuiRefreshLooks, WithNoRecordNothingIsMade) {
  World world;

  const RefreshResult result = foldaway::tui::refresh(world.home.root(), kLoaded);

  ASSERT_TRUE(result.reports) << result.error;
  EXPECT_FALSE(result.reports->status.has_record);
  EXPECT_FALSE(fs::exists(world.home.data_folder()));
  EXPECT_FALSE(fs::exists(world.home.rules_path()));
}

TEST(TuiRefreshLooks, ARecordThatCannotBeReadIsAFailedRefresh) {
  World world;
  fs::create_directories(world.home.data_folder());
  std::ofstream(world.home.database_path()) << "this is not a database, only some text that is long enough";

  const RefreshResult result = foldaway::tui::refresh(world.home.root(), kLoaded);

  EXPECT_FALSE(result.reports);
  EXPECT_FALSE(result.error.empty());
}

}  // namespace
