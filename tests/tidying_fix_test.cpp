// Tidying's fix, in-process: the look, the folder check and the do call, in a temp home folder; these tests check the
// report values, the disk and the Record. The exact text the CLI renders, its prompts and the exit statuses are
// proven by the binary tests (fix_test).
#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <variant>

#include "hooks.hpp"
#include "rules.hpp"
#include "session.hpp"
#include "session_fixture.hpp"
#include "tidying.hpp"
#include "tidying_fix.hpp"

namespace {
namespace fs = std::filesystem;
using foldaway::FixFolder;
using foldaway::FixLook;
using foldaway::FixReport;
using foldaway::Rules;
using foldaway::RulesPurpose;
using session_fixture::World;

const char* kPdfRules = R"(
[[rule]]
name = "PDFs"
destination = "~/Sorted"
extensions = ["pdf"]
)";

void idle_file(const fs::path& path, const std::string& text = "x") {
  fs::create_directories(path.parent_path());
  std::ofstream(path) << text;
  const auto long_ago = std::chrono::system_clock::now() - std::chrono::hours(24 * 30);
  harness::set_file_dates(path, long_ago, long_ago);
}

Rules fix_rules(const World& world) {
  Rules rules = Rules::read(world.home.root(), RulesPurpose::fix);
  rules.leave_out_own_data_folder(world.filesystem);
  return rules;
}

FixLook look(World& world, const fs::path& file) {
  return foldaway::tidying::fix_look(world.home.root(), fix_rules(world), file.string(), world.filesystem,
                                     world.clock);
}

FixFolder folder(World& world, const FixLook& found, const std::string& typed) {
  return foldaway::tidying::fix_folder(world.home.root(), fix_rules(world), found, typed, world.filesystem,
                                       world.clock);
}

FixReport fix(World& world, const FixLook& found, const fs::path& to, bool learn) {
  return foldaway::tidying::fix(world.home.root(), fix_rules(world), found, to, learn, world.filesystem, world.clock);
}

TEST(TidyingFix, AFileInASourceFolderCanBeAskedAbout) {
  World world;
  world.home.write_rules(kPdfRules);
  idle_file(world.home.downloads() / "notes.txt");

  const FixLook found = look(world, world.home.downloads() / "notes.txt");

  EXPECT_EQ(found.ended, FixLook::Ended::in_source);
  EXPECT_TRUE(found.may_ask());
  EXPECT_EQ(found.path, world.home.downloads() / "notes.txt");
  EXPECT_EQ(found.extension, "txt");
  EXPECT_FALSE(found.move);
  // With no Record, the look made nothing at all.
  EXPECT_FALSE(fs::exists(world.home.root() / "Library"));
}

foldaway::Hooks no_wait() {
  foldaway::Hooks hooks;
  hooks.settle_wait = std::chrono::seconds(0);
  return hooks;
}

TEST(TidyingFix, AFileFoldawayMovedIsFoundByItsMoveAndMovedAgain) {
  World world;
  world.home.write_rules(kPdfRules);
  idle_file(world.home.downloads() / "report.pdf");
  const auto run = foldaway::tidying::run(world.home.root(), false, world.filesystem, world.clock, no_wait());
  ASSERT_TRUE(run.run_id);
  const fs::path sorted = world.home.root() / "Sorted" / "report.pdf";

  const FixLook found = look(world, sorted);
  ASSERT_EQ(found.ended, FixLook::Ended::moved_by_foldaway);
  ASSERT_TRUE(found.move);
  EXPECT_EQ(found.move->run_id, *run.run_id);
  EXPECT_EQ(found.move->rule_name, "PDFs");
  EXPECT_EQ(found.move->original, world.home.downloads() / "report.pdf");

  // The Lock was let go when the look returned: another command can take it while the user answers.
  {
    auto taken = foldaway::LockedSession::take(world.home.root(), foldaway::LockedSession::IfNoRecord::create,
                                               foldaway::LockedSession::WhenHeld::refuse, world.filesystem,
                                               world.clock);
    EXPECT_TRUE(std::holds_alternative<foldaway::LockedSession>(taken));
  }

  const FixFolder chosen = folder(world, found, "~/Docs");
  ASSERT_EQ(chosen.ended, FixFolder::Ended::usable);
  EXPECT_EQ(chosen.folder, world.home.root() / "Docs");
  EXPECT_EQ(chosen.offer, FixFolder::Offer::rules_file_covers);
  EXPECT_EQ(chosen.covering_rule, "PDFs");

  const FixReport report = fix(world, found, chosen.folder, false);
  EXPECT_EQ(report.ended, FixReport::Ended::tried);
  EXPECT_TRUE(report.outcome.done);
  EXPECT_EQ(report.outcome.destination, world.home.root() / "Docs" / "report.pdf");
  EXPECT_TRUE(report.outcome.run_id);
  EXPECT_EQ(report.learning, FixReport::Learning::not_asked);
  EXPECT_TRUE(fs::exists(world.home.root() / "Docs" / "report.pdf"));
  EXPECT_FALSE(fs::exists(sorted));
}

TEST(TidyingFix, AFileNeitherMovedByFoldawayNorInASourceFolderIsLeftAlone) {
  World world;
  world.home.write_rules(kPdfRules);
  idle_file(world.home.root() / "Elsewhere" / "notes.txt");

  const FixLook found = look(world, world.home.root() / "Elsewhere" / "notes.txt");

  EXPECT_EQ(found.ended, FixLook::Ended::elsewhere);
  EXPECT_FALSE(found.may_ask());
}

TEST(TidyingFix, NoFileThereOpensNothing) {
  World world;
  world.home.write_rules(kPdfRules);

  const FixLook found = look(world, world.home.downloads() / "missing.pdf");

  EXPECT_EQ(found.ended, FixLook::Ended::no_file);
  EXPECT_EQ(found.path, world.home.downloads() / "missing.pdf");
  EXPECT_FALSE(fs::exists(world.home.root() / "Library"));
}

TEST(TidyingFix, AFolderThatIsNotAFullPathIsNotUsable) {
  World world;
  world.home.write_rules(kPdfRules);
  idle_file(world.home.downloads() / "notes.txt");
  const FixLook found = look(world, world.home.downloads() / "notes.txt");

  EXPECT_EQ(folder(world, found, "Docs").ended, FixFolder::Ended::not_usable);
  EXPECT_EQ(folder(world, found, "~/Docs/../x").ended, FixFolder::Ended::not_usable);
  const FixFolder same = folder(world, found, "~/Downloads");
  EXPECT_EQ(same.ended, FixFolder::Ended::cannot_go_there);
  EXPECT_EQ(same.problem, foldaway::SkipReason::already_in_destination);
}

TEST(TidyingFix, AFileThatChangedBetweenLookAndDoIsNotMoved) {
  World world;
  world.home.write_rules(kPdfRules);
  const fs::path file = world.home.downloads() / "notes.txt";
  idle_file(file);
  const FixLook found = look(world, file);
  ASSERT_TRUE(found.may_ask());

  // Another file now has its name (a new file, so a new identity).
  fs::remove(file);
  idle_file(file, "something else");

  const FixReport report = fix(world, found, world.home.root() / "Docs", false);
  EXPECT_EQ(report.ended, FixReport::Ended::changed_while_answered);
  EXPECT_TRUE(fs::exists(file));
  EXPECT_FALSE(fs::exists(world.home.root() / "Docs"));
}

TEST(TidyingFix, SayingYesLearnsARuleThatTheNextFixOffersAsAlreadySending) {
  World world;
  world.home.write_rules(kPdfRules);
  idle_file(world.home.downloads() / "a.xyz");
  idle_file(world.home.downloads() / "b.xyz");

  const FixLook first = look(world, world.home.downloads() / "a.xyz");
  ASSERT_EQ(first.ended, FixLook::Ended::in_source);
  EXPECT_EQ(first.extension, "xyz");
  const FixFolder chosen = folder(world, first, "~/Docs");
  ASSERT_EQ(chosen.ended, FixFolder::Ended::usable);
  EXPECT_EQ(chosen.offer, FixFolder::Offer::ask);

  const FixReport report = fix(world, first, chosen.folder, true);
  ASSERT_EQ(report.ended, FixReport::Ended::tried);
  EXPECT_TRUE(report.outcome.done);
  ASSERT_EQ(report.learning, FixReport::Learning::added);
  ASSERT_TRUE(report.learned_rule);
  EXPECT_EQ(report.learned_rule->extension, "xyz");
  EXPECT_EQ(report.learned_rule->destination, world.home.root() / "Docs");
  EXPECT_EQ(report.learned_rule->created_by_run, *report.outcome.run_id);

  const FixLook second = look(world, world.home.downloads() / "b.xyz");
  const FixFolder again = folder(world, second, "~/Docs");
  EXPECT_EQ(again.offer, FixFolder::Offer::learned_rule_sends);
  ASSERT_TRUE(again.learned);
  EXPECT_EQ(again.learned->id, report.learned_rule->id);
}

TEST(TidyingFix, ARuleLearnedWhileTheUserAnsweredIsNotAddedTwice) {
  World world;
  world.home.write_rules(kPdfRules);
  idle_file(world.home.downloads() / "a.xyz");
  idle_file(world.home.downloads() / "b.xyz");
  const FixLook first = look(world, world.home.downloads() / "a.xyz");
  const FixLook second = look(world, world.home.downloads() / "b.xyz");
  const fs::path docs = world.home.root() / "Docs";
  ASSERT_EQ(folder(world, second, "~/Docs").offer, FixFolder::Offer::ask);

  const FixReport added = fix(world, first, docs, true);
  ASSERT_EQ(added.learning, FixReport::Learning::added);
  const FixReport later = fix(world, second, docs, true);

  EXPECT_TRUE(later.outcome.done);
  EXPECT_EQ(later.learning, FixReport::Learning::already_sent);
  ASSERT_TRUE(later.learned_rule);
  EXPECT_EQ(later.learned_rule->id, added.learned_rule->id);
}

}  // namespace
