// The Planner asked for a Plan by purpose (a Run, a preview, a setup summary, match only), in-process, with a temp home
// folder and a real Record: each purpose's deliberate differences, and the preview's warning when the Record cannot
// be read.
#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "database.hpp"
#include "hooks.hpp"
#include "journal.hpp"
#include "planner.hpp"
#include "rules.hpp"
#include "session.hpp"
#include "session_fixture.hpp"

namespace {
namespace fs = std::filesystem;
using foldaway::Decision;
using foldaway::Hooks;
using foldaway::LockedSession;
using foldaway::Plan;
using foldaway::Planner;
using foldaway::Rules;
using foldaway::RulesPurpose;
using foldaway::SkipReason;
using session_fixture::World;

// A Clock that reads the real time and records each wait instead of waiting.
class RecordingClock final : public foldaway::Clock {
 public:
  std::chrono::system_clock::time_point now() const override { return std::chrono::system_clock::now(); }
  void wait(std::chrono::seconds length) const override { waits.push_back(length); }
  mutable std::vector<std::chrono::seconds> waits;
};

// Three Rules with no idle time, so a settled file moves at once: PDFs and text files to Documents, and a Learned
// rule (when added) for zip files.
constexpr const char* kRules = R"(sources = ["~/Downloads"]
idle_hours = 0

[[rule]]
name = "PDFs"
destination = "~/Documents"
extensions = ["pdf"]

[[rule]]
name = "Notes"
destination = "~/Documents"
extensions = ["txt"]
)";

void touch(const fs::path& path) { std::ofstream(path) << "x"; }

// The Record, made as a Run would make it, holding: a Move needing review whose original is ~/Downloads/held.pdf (and
// held.txt), the Backlog cutoff at cutoff if given, and an enabled Learned rule sending zip files to ~/Documents.
void make_record(World& world, std::optional<std::chrono::system_clock::time_point> cutoff) {
  fs::create_directories(world.home.data_folder());
  foldaway::Database database(world.home.database_path());
  const auto now = std::chrono::system_clock::now();
  std::vector<foldaway::PlannedMove> moves(2);
  moves[0].original = world.home.downloads() / "held.pdf";
  moves[0].destination = world.home.root() / "Documents" / "held.pdf";
  moves[0].rule_name = "PDFs";
  moves[1].original = world.home.downloads() / "held.txt";
  moves[1].destination = world.home.root() / "Documents" / "held.txt";
  moves[1].rule_name = "Notes";
  std::vector<std::int64_t> ids;
  database.start_run(foldaway::RunKind::sort, now, moves, ids);
  database.mark_needs_review(ids[0], "the rename gave an unexpected error", now);
  database.mark_needs_review(ids[1], "the rename gave an unexpected error", now);
  std::vector<std::int64_t> fix_ids;
  const std::int64_t fix_run = database.start_run(foldaway::RunKind::fix, now, {}, fix_ids);
  std::vector<foldaway::LearnedRule> switched;
  database.add_learned_rule("zip", world.home.root() / "Documents", fix_run, now, switched);
  if (cutoff) database.keep_backlog_cutoff(*cutoff);
}

const Decision& decision_for(const Plan& plan, const std::string& name) {
  for (const Decision& d : plan.decisions) {
    if (d.source.filename() == name) return d;
  }
  throw std::runtime_error("no Decision for " + name);
}

// A locked Session made and recovered, as a Run opens it.
LockedSession open_locked(World& world, const foldaway::Clock& clock) {
  auto opened = LockedSession::open(world.home.root(), LockedSession::IfNoRecord::create,
                                    LockedSession::WhenHeld::refuse, world.filesystem, clock);
  return std::move(std::get<LockedSession>(opened));
}

Hooks wait_of(int seconds) {
  Hooks hooks;
  hooks.settle_wait = std::chrono::seconds(seconds);
  return hooks;
}

TEST(PlannerPurposes, ARunHoldsMovesNeedingReviewAndTheBacklogAndAddsLearnedRules) {
  World world;
  world.home.write_rules(kRules);
  touch(world.home.downloads() / "held.pdf");
  touch(world.home.downloads() / "old.pdf");
  touch(world.home.downloads() / "archive.zip");
  make_record(world, std::chrono::system_clock::now() + std::chrono::hours(1));
  RecordingClock clock;
  LockedSession session = open_locked(world, clock);
  Rules rules = Rules::read(world.home.root(), RulesPurpose::run);

  const auto run = Planner::for_run(session, rules, wait_of(7));

  EXPECT_EQ(decision_for(run.plan, "held.pdf").skip, SkipReason::needs_review);
  EXPECT_EQ(decision_for(run.plan, "held.pdf").detail, "once you have looked: foldaway review resolve 1");
  EXPECT_EQ(decision_for(run.plan, "old.pdf").skip, SkipReason::backlog);
  EXPECT_EQ(decision_for(run.plan, "archive.zip").skip, SkipReason::backlog);  // a Learned rule matched it
  EXPECT_EQ(rules.file().rules.back().extensions, std::vector<std::string>{"zip"});
  EXPECT_TRUE(clock.waits.empty());  // nothing was a candidate to move, so no readiness wait
}

TEST(PlannerPurposes, ARunWaitsTheHooksLengthAndTheDefaultWithoutAHook) {
  for (const std::optional<int> hook : {std::optional<int>(7), std::optional<int>()}) {
    World world;
    world.home.write_rules(kRules);
    touch(world.home.downloads() / "new.pdf");
    RecordingClock clock;
    LockedSession session = open_locked(world, clock);
    Rules rules = Rules::read(world.home.root(), RulesPurpose::run);

    const auto run = Planner::for_run(session, rules, hook ? wait_of(*hook) : Hooks{});

    EXPECT_TRUE(decision_for(run.plan, "new.pdf").moves());
    EXPECT_EQ(clock.waits, std::vector<std::chrono::seconds>{hook ? std::chrono::seconds(*hook)
                                                                   : Planner::kSettleWait});
  }
}

TEST(PlannerPurposes, ARunNeverMovesAFileIntoTheDataFolder) {
  World world;
  world.home.write_rules(R"(sources = ["~/Downloads"]
idle_hours = 0

[[rule]]
name = "Into the data folder"
destination = "~/Library/Application Support/Foldaway/sorted"
extensions = ["pdf"]
)");
  touch(world.home.downloads() / "a.pdf");
  RecordingClock clock;
  LockedSession session = open_locked(world, clock);
  Rules rules = Rules::read(world.home.root(), RulesPurpose::run);

  const auto run = Planner::for_run(session, rules, wait_of(0));

  EXPECT_EQ(decision_for(run.plan, "a.pdf").skip, SkipReason::destination_reserved);
}

TEST(PlannerPurposes, TheSetupSummaryShowsTheBacklogMovingButStillHoldsMovesNeedingReview) {
  World world;
  world.home.write_rules(kRules);
  touch(world.home.downloads() / "held.pdf");
  touch(world.home.downloads() / "old.pdf");
  touch(world.home.downloads() / "archive.zip");
  make_record(world, std::chrono::system_clock::now() + std::chrono::hours(1));
  RecordingClock clock;
  LockedSession session = open_locked(world, clock);
  Rules rules = Rules::read(world.home.root(), RulesPurpose::setup);

  const Plan plan = Planner::setup_summary(session, rules, wait_of(5));

  EXPECT_EQ(decision_for(plan, "held.pdf").skip, SkipReason::needs_review);
  EXPECT_TRUE(decision_for(plan, "old.pdf").moves());
  EXPECT_TRUE(decision_for(plan, "archive.zip").moves());  // the Learned rule is in the summary
  EXPECT_EQ(clock.waits, std::vector<std::chrono::seconds>{std::chrono::seconds(5)});
}

TEST(PlannerPurposes, APreviewHoldsWhatARunHoldsAndGivesNoWarning) {
  World world;
  world.home.write_rules(kRules);
  touch(world.home.downloads() / "held.pdf");
  touch(world.home.downloads() / "old.pdf");
  touch(world.home.downloads() / "archive.zip");
  make_record(world, std::chrono::system_clock::now() + std::chrono::hours(1));
  RecordingClock clock;
  Rules rules = Rules::read(world.home.root(), RulesPurpose::preview);

  const foldaway::PreviewPlan preview =
      Planner::preview(world.home.root(), rules, world.filesystem, clock, wait_of(4), "the dry run");

  EXPECT_FALSE(preview.warning);
  EXPECT_EQ(decision_for(preview.plan, "held.pdf").skip, SkipReason::needs_review);
  EXPECT_EQ(decision_for(preview.plan, "old.pdf").skip, SkipReason::backlog);
  EXPECT_EQ(decision_for(preview.plan, "archive.zip").skip, SkipReason::backlog);
  EXPECT_TRUE(clock.waits.empty());
}

TEST(PlannerPurposes, APreviewWithNoRecordYetMakesNothingAndGivesNoWarning) {
  World world;
  world.home.write_rules(kRules);
  touch(world.home.downloads() / "new.pdf");
  RecordingClock clock;
  Rules rules = Rules::read(world.home.root(), RulesPurpose::preview);

  const foldaway::PreviewPlan preview =
      Planner::preview(world.home.root(), rules, world.filesystem, clock, wait_of(4), "the dry run");

  EXPECT_FALSE(preview.warning);
  EXPECT_TRUE(decision_for(preview.plan, "new.pdf").moves());
  EXPECT_EQ(clock.waits, std::vector<std::chrono::seconds>{std::chrono::seconds(4)});
  EXPECT_FALSE(fs::exists(world.home.data_folder()));
}

TEST(PlannerPurposes, APreviewWithAnUnreadableRecordPlansWithoutHoldsOrLearnedRulesAndWarnsNamingTheCommand) {
  World world;
  world.home.write_rules(kRules);
  touch(world.home.downloads() / "held.pdf");
  touch(world.home.downloads() / "archive.zip");
  fs::create_directories(world.home.data_folder());
  std::ofstream(world.home.database_path()) << "this is not a database, just text long enough to be read as one....";
  RecordingClock clock;
  Rules rules = Rules::read(world.home.root(), RulesPurpose::preview);

  const foldaway::PreviewPlan preview =
      Planner::preview(world.home.root(), rules, world.filesystem, clock, wait_of(0), "\"foldaway why\"");

  ASSERT_TRUE(preview.warning);
  EXPECT_TRUE(preview.warning->ends_with(
      "; \"foldaway why\" cannot tell which files a Move needing review or the Backlog holds back, so it may show "
      "them moving, and it leaves out any Learned rules."))
      << *preview.warning;
  EXPECT_FALSE(preview.warning->starts_with(";"));  // the database's words come first
  EXPECT_TRUE(decision_for(preview.plan, "held.pdf").moves());
  EXPECT_EQ(decision_for(preview.plan, "archive.zip").skip, SkipReason::no_matching_rule);
}

TEST(PlannerPurposes, MatchOnlyNamesTheRuleWithoutHoldsDatesOrAWait) {
  World world;
  world.home.write_rules(kRules);
  touch(world.home.downloads() / "held.pdf");
  touch(world.home.downloads() / "held.txt");
  touch(world.home.downloads() / "photo.jpg");
  make_record(world, std::chrono::system_clock::now() + std::chrono::hours(1));
  RecordingClock clock;
  const Rules rules = Rules::read(world.home.root(), RulesPurpose::preview);

  const Plan plan = Planner::match_only(rules.file(), world.filesystem, clock);

  EXPECT_EQ(decision_for(plan, "held.pdf").rule_name, "PDFs");
  EXPECT_FALSE(decision_for(plan, "held.pdf").skip);  // not held back, not in the Backlog
  EXPECT_FALSE(decision_for(plan, "held.pdf").moves());
  EXPECT_EQ(decision_for(plan, "photo.jpg").skip, SkipReason::no_matching_rule);
  EXPECT_TRUE(clock.waits.empty());
}

}  // namespace
