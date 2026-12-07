// Looking (dry run, why, unsorted), in-process: each command plans with the unlocked Session's Filesystem in a temp
// home folder and returns a report; these tests check the report's values. The exact text the CLI renders is proven by
// the binary tests (dry_run_test, why_test; unsorted in dry_run_test).
#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include "database.hpp"
#include "hooks.hpp"
#include "journal.hpp"
#include "looking.hpp"
#include "rules.hpp"
#include "session_fixture.hpp"

namespace {
namespace fs = std::filesystem;
using foldaway::Decision;
using foldaway::Hooks;
using foldaway::Rules;
using foldaway::RulesNotice;
using foldaway::RulesPurpose;
using foldaway::SkipReason;
using session_fixture::World;

// Rules with no idle time, so a settled file moves at once: PDFs to Documents.
constexpr const char* kRules = R"(sources = ["~/Downloads", "~/Gone"]
idle_hours = 0

[[rule]]
name = "PDFs"
destination = "~/Documents"
extensions = ["pdf"]
)";

void touch(const fs::path& path) { std::ofstream(path) << "x"; }

Rules read_rules(World& world) {
  world.home.write_rules(kRules);
  return Rules::read(world.home.root(), RulesPurpose::preview);
}

void make_unreadable(World& world) {
  fs::create_directories(world.home.data_folder());
  std::ofstream(world.home.database_path()) << "this is not a database, but it is long enough to look like one....";
}

const Decision* decision_for(const foldaway::Plan& plan, const std::string& name) {
  for (const Decision& d : plan.decisions) {
    if (d.source.filename() == name) return &d;
  }
  return nullptr;
}

TEST(LookingDryRun, TheReportHoldsThePlanAndTheFoldersThatCouldNotBeRead) {
  World world;
  touch(world.home.downloads() / "a.pdf");
  touch(world.home.downloads() / "photo.jpg");
  Rules rules = read_rules(world);

  const foldaway::DryRunReport report = foldaway::looking::dry_run(world.home.root(), rules, world.clock, Hooks{});

  ASSERT_TRUE(decision_for(report.plan, "a.pdf"));
  EXPECT_TRUE(decision_for(report.plan, "a.pdf")->moves());
  ASSERT_TRUE(decision_for(report.plan, "photo.jpg"));
  EXPECT_EQ(decision_for(report.plan, "photo.jpg")->skip, SkipReason::no_matching_rule);
  ASSERT_EQ(report.plan.problems.size(), 1u);
  EXPECT_EQ(report.plan.problems[0].folder, world.home.root() / "Gone");
  EXPECT_FALSE(report.warning);
  EXPECT_TRUE(report.left_out.empty());
  EXPECT_FALSE(fs::exists(world.home.data_folder()));
}

TEST(LookingDryRun, ARecordThatCannotBeReadIsAWarningNotAnError) {
  World world;
  touch(world.home.downloads() / "a.pdf");
  make_unreadable(world);
  Rules rules = read_rules(world);

  const foldaway::DryRunReport report = foldaway::looking::dry_run(world.home.root(), rules, world.clock, Hooks{});

  ASSERT_TRUE(report.warning);
  EXPECT_NE(report.warning->find("the dry run cannot tell"), std::string::npos) << *report.warning;
  EXPECT_TRUE(decision_for(report.plan, "a.pdf")->moves());
}

TEST(LookingDryRun, TheDataFolderAsASourceFolderIsLeftOutAndSaidSo) {
  World world;
  world.home.write_rules(R"(sources = ["~/Downloads", "~/Library/Application Support/Foldaway"]
idle_hours = 0
)");
  fs::create_directories(world.home.data_folder());
  Rules rules = Rules::read(world.home.root(), RulesPurpose::preview);

  const foldaway::DryRunReport report = foldaway::looking::dry_run(world.home.root(), rules, world.clock, Hooks{});

  ASSERT_EQ(report.left_out.size(), 1u);
  EXPECT_EQ(report.left_out[0].kind, RulesNotice::Kind::data_folder_left_out);
  EXPECT_EQ(report.plan.folders_read, std::vector<fs::path>{world.home.downloads()});
}

// An enabled Learned rule sending extension's files to ~/Documents, added by a fix Run of its own.
void add_learned_rule(World& world, const std::string& extension) {
  fs::create_directories(world.home.data_folder());
  foldaway::Database database(world.home.database_path());
  const auto now = std::chrono::system_clock::now();
  std::vector<std::int64_t> ids;
  const std::int64_t run = database.start_run(foldaway::RunKind::fix, now, {}, ids);
  std::vector<foldaway::LearnedRule> switched_off;
  database.add_learned_rule(extension, world.home.root() / "Documents", run, now, switched_off);
}

TEST(LookingUnsorted, TheReportListsThePlainFilesNoRuleOrLearnedRuleMatches) {
  World world;
  touch(world.home.downloads() / "a.pdf");
  touch(world.home.downloads() / "b.zip");
  touch(world.home.downloads() / "c.jpg");
  fs::create_directories(world.home.downloads() / "folder");
  add_learned_rule(world, "zip");
  Rules rules = read_rules(world);

  const foldaway::UnsortedReport report = foldaway::looking::unsorted(world.home.root(), rules, world.clock);

  EXPECT_EQ(report.files, std::vector<fs::path>{world.home.downloads() / "c.jpg"});
  EXPECT_FALSE(report.learned_rules_unreadable);
  ASSERT_EQ(report.problems.size(), 1u);
  EXPECT_EQ(report.problems[0].folder, world.home.root() / "Gone");
}

TEST(LookingUnsorted, ARecordThatCannotBeReadLeavesOutTheLearnedRulesWithAWarning) {
  World world;
  touch(world.home.downloads() / "b.zip");
  make_unreadable(world);
  Rules rules = read_rules(world);

  const foldaway::UnsortedReport report = foldaway::looking::unsorted(world.home.root(), rules, world.clock);

  EXPECT_TRUE(report.learned_rules_unreadable);
  EXPECT_EQ(report.files, std::vector<fs::path>{world.home.downloads() / "b.zip"});
}

TEST(LookingUnsorted, WithNoRecordNothingIsMade) {
  World world;
  touch(world.home.downloads() / "c.jpg");
  Rules rules = read_rules(world);

  const foldaway::UnsortedReport report = foldaway::looking::unsorted(world.home.root(), rules, world.clock);

  EXPECT_EQ(report.files.size(), 1u);
  EXPECT_FALSE(report.learned_rules_unreadable);
  EXPECT_FALSE(fs::exists(world.home.data_folder()));
}

// A finished sort Run that moved ~/Downloads/name to ~/Documents/name (the file itself is not made).
void add_sort_move(World& world, const std::string& name) {
  fs::create_directories(world.home.data_folder());
  foldaway::Database database(world.home.database_path());
  const auto now = std::chrono::system_clock::now();
  std::vector<foldaway::PlannedMove> moves(1);
  moves[0].original = world.home.downloads() / name;
  moves[0].destination = world.home.root() / "Documents" / name;
  moves[0].rule_name = "PDFs";
  std::vector<std::int64_t> ids;
  const std::int64_t run = database.start_run(foldaway::RunKind::sort, now, moves, ids);
  database.mark_done(ids[0], now);
  database.finish_run(run, now, {});
}

TEST(LookingWhy, TheReportHoldsOnlyTheMatchingItemsAndStories) {
  World world;
  touch(world.home.downloads() / "a.pdf");
  touch(world.home.downloads() / "other.pdf");
  add_sort_move(world, "a.pdf");
  add_sort_move(world, "moved.pdf");
  Rules rules = read_rules(world);

  const foldaway::WhyReport report = foldaway::looking::why(world.home.root(), rules, "A.PDF", world.clock, Hooks{});

  ASSERT_EQ(report.items.size(), 1u);
  EXPECT_EQ(report.items[0].decision.source, world.home.downloads() / "a.pdf");
  EXPECT_TRUE(report.items[0].decision.moves());
  EXPECT_FALSE(report.items[0].stuck_learned_rule);
  ASSERT_EQ(report.stories.size(), 1u);
  EXPECT_EQ(report.stories[0].front().move.original, world.home.downloads() / "a.pdf");
  EXPECT_TRUE(report.found());
  EXPECT_FALSE(report.history_unreadable);
  ASSERT_EQ(report.problems.size(), 1u);
}

TEST(LookingWhy, APathFindsAFileFoldawayMovedAway) {
  World world;
  add_sort_move(world, "moved.pdf");
  Rules rules = read_rules(world);

  const foldaway::WhyReport report =
      foldaway::looking::why(world.home.root(), rules, "~/Documents/moved.pdf", world.clock, Hooks{});

  EXPECT_TRUE(report.items.empty());
  ASSERT_EQ(report.stories.size(), 1u);
  EXPECT_TRUE(report.found());
}

TEST(LookingWhy, NothingFoundWithNoRecord) {
  World world;
  Rules rules = read_rules(world);

  const foldaway::WhyReport report = foldaway::looking::why(world.home.root(), rules, "x.pdf", world.clock, Hooks{});

  EXPECT_FALSE(report.found());
  EXPECT_FALSE(report.history_unreadable);
  EXPECT_FALSE(fs::exists(world.home.data_folder()));
}

TEST(LookingWhy, ARecordThatCannotBeReadIsAFactNotAnError) {
  World world;
  make_unreadable(world);
  Rules rules = read_rules(world);

  const foldaway::WhyReport report = foldaway::looking::why(world.home.root(), rules, "x.pdf", world.clock, Hooks{});

  EXPECT_FALSE(report.found());
  EXPECT_TRUE(report.history_unreadable);
  EXPECT_TRUE(report.warning);
}

TEST(LookingWhy, ALearnedRuleThatCannotUseItsFolderIsNamed) {
  World world;
  touch(world.home.downloads() / "b.zip");
  add_learned_rule(world, "zip");
  touch(world.home.root() / "Documents");  // a file where the Learned rule's folder should be
  Rules rules = read_rules(world);

  const foldaway::WhyReport report = foldaway::looking::why(world.home.root(), rules, "b.zip", world.clock, Hooks{});

  ASSERT_EQ(report.items.size(), 1u);
  EXPECT_EQ(report.items[0].decision.skip, SkipReason::destination_not_a_folder);
  ASSERT_TRUE(report.items[0].stuck_learned_rule);
  EXPECT_EQ(report.items[0].stuck_learned_rule->extension, "zip");
  EXPECT_EQ(report.items[0].stuck_learned_rule->destination, world.home.root() / "Documents");
}

}  // namespace
