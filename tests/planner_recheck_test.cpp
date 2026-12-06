// The Planner's checks after the Plan, on a real temporary folder: the re-check of one Decision just before its
// rename (which the Mover asks for), the intent record it gives the Mover, and `fix`'s check of a chosen folder. The
// Plan is made first, then the test changes the disk, as another program could in the gap.
#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <string>

#include "filesystem.hpp"
#include "harness.hpp"
#include "planner.hpp"

namespace {
namespace fs = std::filesystem;
using foldaway::Decision;
using foldaway::FolderIdentity;
using foldaway::Plan;
using foldaway::Planner;
using foldaway::SkipReason;
using std::chrono::hours;

// The real disk, except a file's dates where a test sets them (as Spotlight's last-opened date can change while the
// file's size and modified time do not).
class DatedFilesystem final : public foldaway::Filesystem {
 public:
  std::map<fs::path, foldaway::FileDates> dates;

  foldaway::FolderListing list_folder(const fs::path& folder) const override { return real_.list_folder(folder); }
  bool exists(const fs::path& path) const override { return real_.exists(path); }
  std::optional<std::uint64_t> disk_of(const fs::path& path) const override { return real_.disk_of(path); }
  std::optional<FolderIdentity> folder_identity(const fs::path& path) const override {
    return real_.folder_identity(path);
  }
  bool blocked_by_file(const fs::path& path) const override { return real_.blocked_by_file(path); }
  std::optional<foldaway::FileState> file_state(const fs::path& path) const override { return real_.file_state(path); }
  std::optional<foldaway::FileDates> file_dates(const fs::path& path) const override {
    if (auto it = dates.find(path); it != dates.end()) return it->second;
    return real_.file_dates(path);
  }
  fs::path resolved_path(const fs::path& path) const override { return real_.resolved_path(path); }
  std::error_code destination_error(const fs::path& path) const override { return real_.destination_error(path); }
  std::error_code create_folders(const fs::path& folder, std::vector<fs::path>& made) override {
    return real_.create_folders(folder, made);
  }
  std::error_code rename_exclusive(const fs::path& from, const fs::path& to) override {
    return real_.rename_exclusive(from, to);
  }

 private:
  foldaway::RealFilesystem real_;
};

// A clock a test moves by hand; the readiness wait takes no time.
class HandClock final : public foldaway::Clock {
 public:
  std::chrono::system_clock::time_point at = std::chrono::system_clock::now();
  std::chrono::system_clock::time_point now() const override { return at; }
  void wait(std::chrono::seconds) const override {}
};

const auto kLongAgo = std::chrono::system_clock::now() - hours(24 * 30);

void touch(const fs::path& p, const std::string& text = "x") {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << text;
  harness::set_file_dates(p, kLongAgo, kLongAgo);
}

// Downloads holding a.pdf, idle for long, and a PDFs Rule (idle time 24 hours) to Sorted, which does not exist yet.
struct World {
  harness::Sandbox sandbox;
  DatedFilesystem disk;
  HandClock clock;
  foldaway::RulesFile rules;
  Planner planner{disk, clock, std::chrono::seconds(0)};
  std::set<FolderIdentity> made_this_run;

  World() {
    rules.sources = {sandbox.downloads()};
    foldaway::Rule pdfs;
    pdfs.name = "PDFs";
    pdfs.destination = sorted();
    pdfs.extensions = {"pdf"};
    rules.rules = {pdfs};
    touch(file());
  }
  fs::path sorted() const { return sandbox.root() / "Sorted"; }
  fs::path file() const { return sandbox.downloads() / "a.pdf"; }

  Plan plan_moving() {
    Plan plan = planner.plan(rules);
    EXPECT_EQ(plan.decisions.size(), 1u);
    EXPECT_TRUE(plan.decisions.at(0).moves());
    return plan;
  }
  // The re-check of the Plan's one Decision; "" when nothing changed.
  std::string recheck(const Plan& plan, Planner::RecheckDepth depth = Planner::RecheckDepth::full) {
    std::string detail;
    const auto reason =
        planner.recheck(plan.decisions.at(0), rules, plan.source_folders, made_this_run, depth, detail);
    if (!reason) return "";
    std::string text = foldaway::describe(*reason);
    if (!detail.empty()) text += " (" + detail + ")";
    return text;
  }
};

}  // namespace

TEST(PlannerRecheck, NothingChangedPasses) {
  World world;
  const Plan plan = world.plan_moving();

  EXPECT_EQ(world.recheck(plan), "");
}

TEST(PlannerRecheck, FileChangedSinceTheReadinessCheckIsStillDownloading) {
  World world;
  const Plan plan = world.plan_moving();
  touch(world.file(), "grown since the plan");

  EXPECT_EQ(world.recheck(plan), "still downloading (changed since it was checked)");
}

TEST(PlannerRecheck, FileGoneCannotBeRead) {
  World world;
  const Plan plan = world.plan_moving();
  fs::remove(world.file());

  EXPECT_EQ(world.recheck(plan), "file cannot be read (gone or unreadable)");
}

TEST(PlannerRecheck, SourceFolderReplacedUnderTheSameName) {
  World world;
  const Plan plan = world.plan_moving();
  fs::rename(world.sandbox.downloads(), world.sandbox.root() / "Old Downloads");
  touch(world.file());

  EXPECT_EQ(world.recheck(plan), "folder changed since planning (the Source folder)");
}

TEST(PlannerRecheck, SourceFolderGone) {
  World world;
  const Plan plan = world.plan_moving();
  fs::rename(world.sandbox.downloads(), world.sandbox.root() / "Old Downloads");

  EXPECT_EQ(world.recheck(plan), "folder changed since planning (the Source folder is gone)");
}

TEST(PlannerRecheck, DestinationFolderSomeoneElseMadeIsAChange) {
  World world;
  const Plan plan = world.plan_moving();
  fs::create_directories(world.sorted());

  EXPECT_EQ(world.recheck(plan), "folder changed since planning (the destination folder)");
}

TEST(PlannerRecheck, DestinationFolderThisRunMadeIsNoChange) {
  World world;
  const Plan plan = world.plan_moving();
  fs::create_directories(world.sorted());
  world.made_this_run.insert(*world.disk.folder_identity(world.sorted()));

  EXPECT_EQ(world.recheck(plan), "");
}

TEST(PlannerRecheck, DestinationNowAFileIsNoFolder) {
  World world;
  const Plan plan = world.plan_moving();
  touch(world.sorted());

  EXPECT_EQ(world.recheck(plan), "destination is not a folder");
}

// The idle time is counted to the time of the check, not the Plan's time: opened an hour after the Plan, the file is
// an hour from being opened at the check (not idle yet), where by the Plan's time the date would be in the future.
TEST(PlannerRecheck, IdleTimeIsCountedToTheTimeOfTheCheck) {
  World world;
  const Plan plan = world.plan_moving();
  world.disk.dates[world.file()] = foldaway::FileDates{kLongAgo, kLongAgo, plan.planned_at + hours(1)};
  world.clock.at = plan.planned_at + hours(2);

  EXPECT_EQ(world.recheck(plan), "not idle yet (23 hours left, counted from when it was last opened)");
}

TEST(PlannerRecheck, QuickCheckDoesNotReadTheDatesAgain) {
  World world;
  const Plan plan = world.plan_moving();
  world.disk.dates[world.file()] = foldaway::FileDates{kLongAgo, kLongAgo, plan.planned_at + hours(1)};
  world.clock.at = plan.planned_at + hours(2);

  EXPECT_EQ(world.recheck(plan, Planner::RecheckDepth::quick), "");
}

TEST(PlannerIntent, MovingDecisionGivesWhatTheIntentRecordHolds) {
  World world;
  world.rules.idle_hours = 5;
  const Plan plan = world.plan_moving();

  const auto intent = world.planner.intent(plan.decisions.at(0), world.rules);

  ASSERT_TRUE(intent);
  EXPECT_EQ(intent->original, world.file());
  EXPECT_EQ(intent->destination, world.sorted() / "a.pdf");
  EXPECT_EQ(intent->rule_name, "PDFs");
  EXPECT_NE(intent->rule_frozen.find("idle_hours = 5"), std::string::npos) << intent->rule_frozen;
  EXPECT_EQ(intent->identity, *world.disk.file_state(world.file()));
  EXPECT_FALSE(intent->reverses);
  EXPECT_FALSE(intent->put_back);
  EXPECT_FALSE(intent->fixes);
}

TEST(PlannerIntent, DecisionLeftAloneGivesNone) {
  World world;
  touch(world.sandbox.downloads() / "notes.txt");
  const Plan plan = world.planner.plan(world.rules);
  ASSERT_EQ(plan.decisions.size(), 2u);
  ASSERT_EQ(plan.decisions.at(1).skip, SkipReason::no_matching_rule);

  EXPECT_FALSE(world.planner.intent(plan.decisions.at(1), world.rules));
}

namespace {
// fix's check of a folder for World's a.pdf; "" when it may go there.
std::string fix_folder(World& world, const fs::path& folder) {
  std::string detail;
  const auto reason = Planner::fix_folder_problem(world.disk, world.clock, world.sandbox.root(), world.rules,
                                                  world.file(), folder, detail);
  if (!reason) return "";
  std::string text = foldaway::describe(*reason);
  if (!detail.empty()) text += " (" + detail + ")";
  return text;
}
}  // namespace

TEST(PlannerFixFolder, OrdinaryFolderIsFine) {
  World world;

  EXPECT_EQ(fix_folder(world, world.sorted()), "");
}

TEST(PlannerFixFolder, DataFolderIsReserved) {
  World world;

  EXPECT_EQ(fix_folder(world, world.sandbox.data_folder()), "destination is foldaway's own data folder");
}

TEST(PlannerFixFolder, TheFilesOwnFolderIsAlreadyItsDestination) {
  World world;

  EXPECT_EQ(fix_folder(world, world.sandbox.downloads()), "already in its destination folder");
}

TEST(PlannerFixFolder, AnotherSourceFolderBySpellingIsRefused) {
  World world;
  const fs::path inbox = world.sandbox.root() / "Inbox";
  fs::create_directories(inbox);
  world.rules.sources.push_back(inbox);

  EXPECT_EQ(fix_folder(world, world.sandbox.root() / "inbox"), "destination is a Source folder");
}

TEST(PlannerFixFolder, SourceFolderNotMadeYetIsRefused) {
  World world;
  const fs::path later = world.sandbox.root() / "Later";
  world.rules.sources.push_back(later);

  EXPECT_EQ(fix_folder(world, later), "destination is a Source folder");
}
