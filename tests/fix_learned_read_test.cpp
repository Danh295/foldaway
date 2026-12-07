// `fix` when the Learned rules cannot be read (review fix of the core reshape). Before the reshape, fix printed where
// the file is, asked where it should go and checked that folder before it read the Learned rules, so a failed read
// was told only then. The look now reads them under its Lock; the failure must still come out at the same point, with
// the same words and exit status. The read is made to fail by dropping the Learned-rules table from a Record that
// exists.
#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include "db_reader.hpp"
#include "harness.hpp"
#include "rules.hpp"
#include "session_fixture.hpp"
#include "tidying_fix.hpp"

namespace {
namespace fs = std::filesystem;
using foldaway::FixFolder;
using foldaway::FixLook;
using foldaway::Rules;
using foldaway::RulesPurpose;
using session_fixture::World;

const char* kPdfRules = R"(
[[rule]]
name = "PDFs"
destination = "~/Sorted"
extensions = ["pdf"]
)";

void idle_file(const fs::path& path) {
  fs::create_directories(path.parent_path());
  std::ofstream(path) << "x";
  const auto long_ago = std::chrono::system_clock::now() - std::chrono::hours(24 * 30);
  harness::set_file_dates(path, long_ago, long_ago);
}

// A Record with no Learned-rules table, made by a Run that moves nothing.
void record_without_learned_rules(const harness::Sandbox& sandbox) {
  const harness::Result run = sandbox.run({"run"});
  ASSERT_TRUE(fs::exists(sandbox.database_path())) << run.out << run.err;
  harness::execute(sandbox.database_path(), "DROP TABLE learned_rules");
}

Rules fix_rules(const World& world) {
  Rules rules = Rules::read(world.home.root(), RulesPurpose::fix);
  rules.leave_out_own_data_folder(world.filesystem);
  return rules;
}

}  // namespace

TEST(FixLearnedRead, TheFailureIsToldAfterTheFolderIsAskedForAndChecked) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  record_without_learned_rules(sandbox);
  idle_file(sandbox.downloads() / "notes.xyz");
  fs::create_directories(sandbox.root() / "Docs");

  const harness::Result fix =
      sandbox.run_with_answers({"fix", (sandbox.downloads() / "notes.xyz").string()}, "~/Docs\n");

  EXPECT_EQ(fix.exit_status, 1);
  EXPECT_EQ(fix.out,
            "notes.xyz is in the Source folder ~/Downloads.\n"
            "Where should it go? Type a folder starting with / or ~/ (nothing cancels): ");
  EXPECT_EQ(fix.err, "foldaway: database prepare failed: no such table: learned_rules; nothing was moved.\n");
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "notes.xyz"));
}

TEST(FixLearnedRead, AnUnusableFolderIsToldBeforeTheFailure) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  record_without_learned_rules(sandbox);
  idle_file(sandbox.downloads() / "notes.xyz");

  const harness::Result fix =
      sandbox.run_with_answers({"fix", (sandbox.downloads() / "notes.xyz").string()}, "Docs\n");

  EXPECT_EQ(fix.exit_status, 1);
  EXPECT_EQ(fix.err,
            "\"Docs\" is not a folder foldaway can use: type a full path starting with / or ~/, with no \"..\". "
            "Nothing was moved.\n");
}

TEST(FixLearnedRead, TheLookMayStillAskAndTheFolderCheckReportsTheFailure) {
  World world;
  world.home.write_rules(kPdfRules);
  record_without_learned_rules(world.home);
  // A rules-file Rule covers .pdf; the read failed before that was looked at, so the failure still wins.
  idle_file(world.home.downloads() / "report.pdf");
  fs::create_directories(world.home.root() / "Docs");

  const FixLook found = foldaway::tidying::fix_look(world.home.root(), fix_rules(world),
                                                    (world.home.downloads() / "report.pdf").string(),
                                                    world.filesystem, world.clock);
  ASSERT_EQ(found.ended, FixLook::Ended::in_source);
  ASSERT_TRUE(found.may_ask());

  const FixFolder folder = foldaway::tidying::fix_folder(world.home.root(), fix_rules(world), found, "~/Docs",
                                                         world.filesystem, world.clock);
  EXPECT_EQ(folder.ended, FixFolder::Ended::record_unreadable);
  EXPECT_EQ(folder.database_error, "database prepare failed: no such table: learned_rules");
}

TEST(FixLearnedRead, AFileWithNoExtensionNeedsNoLearnedRules) {
  World world;
  world.home.write_rules(kPdfRules);
  record_without_learned_rules(world.home);
  idle_file(world.home.downloads() / "README");
  fs::create_directories(world.home.root() / "Docs");

  const FixLook found = foldaway::tidying::fix_look(world.home.root(), fix_rules(world),
                                                    (world.home.downloads() / "README").string(), world.filesystem,
                                                    world.clock);
  ASSERT_TRUE(found.may_ask());
  const FixFolder folder = foldaway::tidying::fix_folder(world.home.root(), fix_rules(world), found, "~/Docs",
                                                         world.filesystem, world.clock);
  EXPECT_EQ(folder.ended, FixFolder::Ended::usable);
  EXPECT_EQ(folder.offer, FixFolder::Offer::none);
}
