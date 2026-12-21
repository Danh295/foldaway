// The Planner with a made-up disk and a fixed clock: cases that are hard to stage on a real disk.
#include <gtest/gtest.h>

#include <chrono>
#include <limits>
#include <map>
#include <functional>
#include <set>
#include <vector>

#include "planner.hpp"

namespace {
using foldaway::Decision;
using foldaway::EntryKind;
using foldaway::FolderEntry;
using foldaway::FolderListing;
using foldaway::Plan;
using foldaway::Planner;
using foldaway::Rule;
using foldaway::RulesFile;
using foldaway::SkipReason;
namespace fs = std::filesystem;

class FakeFilesystem final : public foldaway::Filesystem {
 public:
  std::map<fs::path, FolderListing> folders;
  std::set<fs::path> taken;              // paths that exist besides the folders' own entries
  std::map<fs::path, std::uint64_t> disks;  // folder -> disk; paths under it share it
  // A file's size and modified time where a test sets them; otherwise its listed size and a fixed modified time.
  std::map<fs::path, foldaway::FileState> states;
  // A file's dates; a file not listed here was added and last changed long ago, so it is idle.
  std::map<fs::path, foldaway::FileDates> dates;
  std::set<fs::path> unreadable;  // files whose dates cannot be read

  FolderListing list_folder(const fs::path& folder) const override {
    auto it = folders.find(folder);
    if (it == folders.end()) return {{}, std::make_error_code(std::errc::no_such_file_or_directory)};
    return it->second;
  }
  std::set<fs::path> every_name_taken;  // folders in which every name counts as taken (as when none can be looked at)
  bool exists(const fs::path& path) const override {
    if (taken.contains(path) || every_name_taken.contains(path.parent_path())) return true;
    auto it = folders.find(path.parent_path());
    if (it == folders.end()) return false;
    for (const FolderEntry& e : it->second.entries) {
      if (e.name == path.filename().string()) return true;
    }
    return false;
  }
  mutable std::map<fs::path, int> disk_lookups;  // how many times disk_of was asked about each path
  std::optional<std::uint64_t> disk_of(const fs::path& path) const override {
    ++disk_lookups[path];
    for (fs::path at = path;; at = at.parent_path()) {
      if (auto it = disks.find(at); it != disks.end()) return it->second;
      if (!at.has_relative_path()) return std::nullopt;
    }
  }
  std::set<fs::path> blocked;  // destinations a regular file stands in the way of
  bool blocked_by_file(const fs::path& path) const override { return blocked.contains(path); }
  std::optional<foldaway::FileState> file_state(const fs::path& path) const override {
    if (auto it = states.find(path); it != states.end()) return it->second;
    auto it = folders.find(path.parent_path());
    if (it == folders.end()) return std::nullopt;
    for (const FolderEntry& e : it->second.entries) {
      // Like the real disk: only a plain file has a FileState.
      if (e.name == path.filename().string() && e.kind == EntryKind::regular_file) {
        return foldaway::FileState{e.size_bytes};
      }
    }
    return std::nullopt;
  }
  mutable int date_lookups = 0;  // how many times file_dates was asked
  std::optional<foldaway::FileDates> file_dates(const fs::path& path) const override {
    ++date_lookups;
    if (unreadable.contains(path)) return std::nullopt;
    if (auto it = dates.find(path); it != dates.end()) return it->second;
    const auto long_ago = std::chrono::system_clock::time_point(std::chrono::hours(24 * 10000));
    return foldaway::FileDates{long_ago, long_ago, std::nullopt};
  }
  fs::path resolved_path(const fs::path& path) const override { return path; }  // no links on this disk
  std::map<fs::path, std::errc> uncheckable;  // destination folders foldaway may not look at or inside
  std::error_code destination_error(const fs::path& path) const override {
    if (auto it = uncheckable.find(path); it != uncheckable.end()) return std::make_error_code(it->second);
    return {};
  }
  // The Planner never changes the disk; these only satisfy the interface.
  std::error_code create_folders(const fs::path&, std::vector<fs::path>&) override {
    return std::make_error_code(std::errc::read_only_file_system);
  }
  std::error_code rename_exclusive(const fs::path&, const fs::path&) override {
    return std::make_error_code(std::errc::read_only_file_system);
  }
  // Each listed folder is its own folder; nothing else is a folder.
  std::optional<foldaway::FolderIdentity> folder_identity(const fs::path& path) const override {
    if (!folders.contains(path)) return std::nullopt;
    return foldaway::FolderIdentity{0, std::hash<std::string>{}(path.string())};
  }
};

class FixedClock final : public foldaway::Clock {
 public:
  explicit FixedClock(std::chrono::system_clock::time_point t) : t_(t) {}
  std::chrono::system_clock::time_point now() const override { return t_; }
  // Waiting takes no real time: it is recorded, and the test's hook runs instead, so a test can change the disk
  // between the Planner's two looks at a file.
  void wait(std::chrono::seconds how_long) const override {
    waits.push_back(how_long);
    if (on_wait) on_wait();
  }
  mutable std::vector<std::chrono::seconds> waits;
  std::function<void()> on_wait;

 private:
  std::chrono::system_clock::time_point t_;
};

Rule rule(std::string name, fs::path destination, std::vector<std::string> extensions) {
  Rule r;
  r.name = std::move(name);
  r.destination = std::move(destination);
  r.extensions = std::move(extensions);
  return r;
}

FolderEntry file(std::string name) { return {std::move(name), EntryKind::regular_file, 10}; }

const auto kNoon = std::chrono::system_clock::time_point(std::chrono::hours(24 * 20000));

}  // namespace

TEST(Planner, StampsThePlanWithTheClocksTime) {
  FakeFilesystem disk;
  disk.folders["/in"] = {};
  RulesFile rules;
  rules.sources = {"/in"};
  FixedClock clock(kNoon);

  const Plan plan = Planner(disk, clock).plan(rules);

  EXPECT_EQ(plan.planned_at, kNoon);
  EXPECT_TRUE(plan.decisions.empty());
}

TEST(Planner, UnknownDestinationDiskIsTreatedAsADifferentDisk) {
  FakeFilesystem disk;
  disk.folders["/in"] = {{file("a.pdf")}, {}};
  disk.disks["/in"] = 1;  // nothing says which disk /out is on
  RulesFile rules;
  rules.sources = {"/in"};
  rules.rules = {rule("PDFs", "/out", {"pdf"})};
  FixedClock clock(kNoon);

  const Plan plan = Planner(disk, clock).plan(rules);

  ASSERT_EQ(plan.decisions.size(), 1u);
  EXPECT_EQ(plan.decisions[0].skip, SkipReason::different_disk);
  EXPECT_EQ(plan.decisions[0].rule_name, "PDFs");
  EXPECT_TRUE(plan.decisions[0].destination.empty());
}

TEST(Planner, SkippedFileDoesNotTakeANameFromOneThatMoves) {
  // Two Source folders on different disks both hold report.pdf for /out on disk 1. Only the one on disk 1 moves,
  // and it keeps the plain name even though the other was listed first.
  FakeFilesystem disk;
  disk.folders["/a"] = {{file("report.pdf")}, {}};
  disk.folders["/b"] = {{file("report.pdf")}, {}};
  disk.disks = {{"/a", 2}, {"/b", 1}, {"/out", 1}};
  RulesFile rules;
  rules.sources = {"/a", "/b"};
  rules.rules = {rule("PDFs", "/out", {"pdf"})};
  FixedClock clock(kNoon);

  const Plan plan = Planner(disk, clock).plan(rules);

  ASSERT_EQ(plan.decisions.size(), 2u);
  EXPECT_EQ(plan.decisions[0].skip, SkipReason::different_disk);
  EXPECT_TRUE(plan.decisions[1].moves());
  EXPECT_EQ(plan.decisions[1].destination, fs::path("/out/report.pdf"));
}

TEST(Planner, CounterNamesKeepTheExtensionAndHandleHiddenAndExtensionlessNames) {
  FakeFilesystem disk;
  disk.folders["/in"] = {{file("archive.tar.gz"), file(".env"), file("README"), file("notes.")}, {}};
  disk.disks["/"] = 1;
  disk.taken = {"/out/archive.tar.gz", "/out/.env", "/out/README", "/out/notes."};
  RulesFile rules;
  rules.sources = {"/in"};
  Rule everything;
  everything.name = "All";
  everything.destination = "/out";
  rules.rules = {everything};
  FixedClock clock(kNoon);

  const Plan plan = Planner(disk, clock).plan(rules);

  ASSERT_EQ(plan.decisions.size(), 4u);  // sorted by name, letter case ignored
  EXPECT_EQ(plan.decisions[0].destination, fs::path("/out/.env (2)"));
  EXPECT_EQ(plan.decisions[1].destination, fs::path("/out/archive.tar (2).gz"));
  EXPECT_EQ(plan.decisions[2].destination, fs::path("/out/notes. (2)"));
  EXPECT_EQ(plan.decisions[3].destination, fs::path("/out/README (2)"));
}

TEST(Planner, FilesArePlannedLetterCaseIgnoredWithNamesDifferingOnlyInCaseInByteOrder) {
  FakeFilesystem disk;
  // A case-sensitive disk can hold both "Notes.txt" and "notes.txt".
  disk.folders["/in"] = {{file("notes.txt"), file("Zoom.pkg"), file("Notes.txt"), file("apple.pdf")}, {}};
  disk.disks["/"] = 1;
  RulesFile rules;
  rules.sources = {"/in"};
  Rule everything;
  everything.name = "All";
  everything.destination = "/out";
  rules.rules = {everything};
  FixedClock clock(kNoon);

  const Plan plan = Planner(disk, clock).plan(rules);

  std::vector<std::string> names;
  for (const auto& d : plan.decisions) names.push_back(d.source.filename().string());
  EXPECT_EQ(names, (std::vector<std::string>{"apple.pdf", "Notes.txt", "notes.txt", "Zoom.pkg"}));
}

TEST(Planner, ATrailingSlashDoesNotMakeANewFolderADifferentOne) {
  // Nothing on this made-up disk has a folder identity for /x, so names are claimed by path.
  FakeFilesystem disk;
  disk.folders["/a"] = {{file("report.pdf")}, {}};
  disk.folders["/b"] = {{{"report.pdf", EntryKind::regular_file, 99}}, {}};
  disk.disks["/"] = 1;
  RulesFile rules;
  rules.sources = {"/a", "/b"};
  Rule small = rule("Small", "/x/PDFs/", {});
  small.max_size_bytes = 10;
  rules.rules = {small, rule("Big", "/x/PDFs", {})};
  FixedClock clock(kNoon);

  const Plan plan = Planner(disk, clock).plan(rules);

  ASSERT_EQ(plan.decisions.size(), 2u);
  EXPECT_EQ(plan.decisions[0].destination.filename(), fs::path("report.pdf"));
  EXPECT_EQ(plan.decisions[1].destination, fs::path("/x/PDFs/report (2).pdf"));
}

TEST(Planner, OtherKindsOfEntryAreWrongKindOfItem) {
  FakeFilesystem disk;
  disk.folders["/in"] = {{{"pipe", EntryKind::other, 0}}, {}};
  disk.disks["/"] = 1;
  RulesFile rules;
  rules.sources = {"/in"};
  Rule everything;
  everything.name = "All";
  everything.destination = "/out";
  rules.rules = {everything};
  FixedClock clock(kNoon);

  const Plan plan = Planner(disk, clock).plan(rules);

  ASSERT_EQ(plan.decisions.size(), 1u);
  EXPECT_EQ(plan.decisions[0].skip, SkipReason::wrong_kind_of_item);
  EXPECT_EQ(plan.decisions[0].detail, "not a plain file");
  EXPECT_TRUE(plan.decisions[0].rule_name.empty());
}

// Readiness (ticket 05): a file under an ordinary name must keep the same size and modified time across two looks
// a few seconds apart. The wait goes through the clock, so these tests take no real time.

TEST(Planner, FileWhoseSizeChangesWhileBeingCheckedIsStillDownloading) {
  FakeFilesystem disk;
  disk.folders["/in"] = {{file("growing.pdf"), file("done.pdf")}, {}};
  disk.disks["/"] = 1;
  RulesFile rules;
  rules.sources = {"/in"};
  rules.rules = {rule("PDFs", "/out", {"pdf"})};
  FixedClock clock(kNoon);
  clock.on_wait = [&] { disk.states["/in/growing.pdf"] = {20}; };

  const Plan plan = Planner(disk, clock).plan(rules);

  ASSERT_EQ(plan.decisions.size(), 2u);  // sorted by name
  EXPECT_TRUE(plan.decisions[0].moves());
  EXPECT_EQ(plan.decisions[1].skip, SkipReason::still_downloading);
  EXPECT_EQ(plan.decisions[1].detail, "changed while being checked");
  EXPECT_TRUE(plan.decisions[1].destination.empty());
  EXPECT_EQ(clock.waits, std::vector<std::chrono::seconds>{Planner::kSettleWait});
}

TEST(Planner, FileWhoseModifiedTimeAloneChangesIsStillDownloading) {
  FakeFilesystem disk;
  disk.folders["/in"] = {{file("paused.pdf")}, {}};
  disk.disks["/"] = 1;
  RulesFile rules;
  rules.sources = {"/in"};
  rules.rules = {rule("PDFs", "/out", {"pdf"})};
  FixedClock clock(kNoon);
  clock.on_wait = [&] { disk.states["/in/paused.pdf"] = {10, 0, 1}; };

  const Plan plan = Planner(disk, clock).plan(rules);

  ASSERT_EQ(plan.decisions.size(), 1u);
  EXPECT_EQ(plan.decisions[0].skip, SkipReason::still_downloading);
}

TEST(Planner, FileThatCannotBeLookedAtAgainIsLeftAloneWithAReason) {
  // Gone, or unreadable (say the folder lost its permission): either way it is reported, never silently dropped.
  FakeFilesystem disk;
  disk.folders["/in"] = {{file("a.pdf"), file("b.pdf")}, {}};
  disk.disks["/"] = 1;
  RulesFile rules;
  rules.sources = {"/in"};
  rules.rules = {rule("PDFs", "/out", {"pdf"})};
  FixedClock clock(kNoon);
  clock.on_wait = [&] { disk.folders["/in"] = {{file("b.pdf")}, {}}; };

  const Plan plan = Planner(disk, clock).plan(rules);

  ASSERT_EQ(plan.decisions.size(), 2u);
  EXPECT_EQ(plan.decisions[0].skip, SkipReason::unreadable_file);
  EXPECT_EQ(plan.decisions[0].detail, "gone or unreadable while being checked");
  EXPECT_TRUE(plan.decisions[1].moves());
}

TEST(Planner, DestinationThatChangesDuringTheWaitIsCheckedAgain) {
  FakeFilesystem disk;
  disk.folders["/in"] = {{file("a.pdf")}, {}};
  disk.disks["/"] = 1;
  RulesFile rules;
  rules.sources = {"/in"};
  rules.rules = {rule("PDFs", "/out", {"pdf"})};
  FixedClock clock(kNoon);
  clock.on_wait = [&] { disk.blocked.insert("/out"); };  // someone puts a file named "out" there

  const Plan plan = Planner(disk, clock).plan(rules);

  ASSERT_EQ(plan.decisions.size(), 1u);
  EXPECT_EQ(plan.decisions[0].skip, SkipReason::destination_not_a_folder);
  EXPECT_TRUE(plan.decisions[0].destination.empty());
}

TEST(Planner, FileReplacedByAnotherWithTheSameSizeAndTimeIsStillDownloading) {
  FakeFilesystem disk;
  disk.folders["/in"] = {{file("a.pdf")}, {}};
  disk.disks["/"] = 1;
  RulesFile rules;
  rules.sources = {"/in"};
  rules.rules = {rule("PDFs", "/out", {"pdf"})};
  FixedClock clock(kNoon);
  clock.on_wait = [&] { disk.states["/in/a.pdf"] = {10, 0, 0, 0, 7}; };  // same size and time, another inode

  const Plan plan = Planner(disk, clock).plan(rules);

  ASSERT_EQ(plan.decisions.size(), 1u);
  EXPECT_EQ(plan.decisions[0].skip, SkipReason::still_downloading);
}

TEST(Planner, OnlyFilesThatWouldMoveAreChecked) {
  // A file no Rule matches keeps that reason even while it changes, and costs no wait.
  FakeFilesystem disk;
  disk.folders["/in"] = {{file("notes.txt")}, {}};
  disk.disks["/"] = 1;
  RulesFile rules;
  rules.sources = {"/in"};
  rules.rules = {rule("PDFs", "/out", {"pdf"})};
  FixedClock clock(kNoon);

  const Plan plan = Planner(disk, clock).plan(rules);

  ASSERT_EQ(plan.decisions.size(), 1u);
  EXPECT_EQ(plan.decisions[0].skip, SkipReason::no_matching_rule);
  EXPECT_TRUE(clock.waits.empty());
}

TEST(Planner, AChangingFileDoesNotTakeTheNameFromASettledOne) {
  // Two Source folders both hold report.pdf for /out. The first is still being written, so the second keeps the
  // plain name.
  FakeFilesystem disk;
  disk.folders["/a"] = {{file("report.pdf")}, {}};
  disk.folders["/b"] = {{file("report.pdf")}, {}};
  disk.disks["/"] = 1;
  RulesFile rules;
  rules.sources = {"/a", "/b"};
  rules.rules = {rule("PDFs", "/out", {"pdf"})};
  FixedClock clock(kNoon);
  clock.on_wait = [&] { disk.states["/a/report.pdf"] = {99}; };

  const Plan plan = Planner(disk, clock).plan(rules);

  ASSERT_EQ(plan.decisions.size(), 2u);
  EXPECT_EQ(plan.decisions[0].skip, SkipReason::still_downloading);
  EXPECT_EQ(plan.decisions[1].destination, fs::path("/out/report.pdf"));
}

TEST(Planner, NoWaitWhenNoFileNeedsTheCheck) {
  FakeFilesystem disk;
  disk.folders["/in"] = {{{"folder", EntryKind::directory, 0}, file(".DS_Store"), file("x.pdf.crdownload")}, {}};
  disk.disks["/"] = 1;
  RulesFile rules;
  rules.sources = {"/in"};
  rules.rules = {rule("PDFs", "/out", {"pdf"})};
  FixedClock clock(kNoon);

  const Plan plan = Planner(disk, clock).plan(rules);

  ASSERT_EQ(plan.decisions.size(), 3u);
  EXPECT_TRUE(clock.waits.empty());
}

TEST(Planner, SeveralSourceFoldersShareOneWait) {
  FakeFilesystem disk;
  disk.folders["/a"] = {{file("one.pdf")}, {}};
  disk.folders["/b"] = {{file("two.pdf")}, {}};
  disk.disks["/"] = 1;
  RulesFile rules;
  rules.sources = {"/a", "/b"};
  rules.rules = {rule("PDFs", "/out", {"pdf"})};
  FixedClock clock(kNoon);

  const Plan plan = Planner(disk, clock).plan(rules);

  ASSERT_EQ(plan.decisions.size(), 2u);
  EXPECT_TRUE(plan.decisions[0].moves());
  EXPECT_TRUE(plan.decisions[1].moves());
  EXPECT_EQ(clock.waits.size(), 1u);
}

TEST(Planner, FileThatChangesBetweenPlanningAndTheMoveFailsTheCheckBeforeTheMove) {
  FakeFilesystem disk;
  disk.folders["/in"] = {{file("a.pdf"), file("b.pdf")}, {}};
  disk.disks["/"] = 1;
  RulesFile rules;
  rules.sources = {"/in"};
  rules.rules = {rule("PDFs", "/out", {"pdf"})};
  FixedClock clock(kNoon);
  const Planner planner(disk, clock);
  const Plan plan = planner.plan(rules);
  ASSERT_EQ(plan.decisions.size(), 2u);
  ASSERT_TRUE(plan.decisions[0].moves());
  ASSERT_TRUE(plan.decisions[1].moves());

  disk.states["/in/a.pdf"] = {11};  // a.pdf starts changing after the Plan was made

  EXPECT_FALSE(planner.still_settled(plan.decisions[0]));
  EXPECT_TRUE(planner.still_settled(plan.decisions[1]));
}

// Idle time. kNoon is "now"; each file's dates are set in hours before it.

namespace {
using std::chrono::hours;
using std::chrono::seconds;

foldaway::FileDates dates(std::optional<hours> added_ago, hours changed_ago,
                          std::optional<hours> opened_ago = std::nullopt) {
  foldaway::FileDates d;
  if (added_ago) d.added = kNoon - *added_ago;
  d.modified = kNoon - changed_ago;
  if (opened_ago) d.last_opened = kNoon - *opened_ago;
  return d;
}

// One Source folder /in holding a.pdf with the given dates, one PDFs Rule to /out on the same disk.
struct IdleWorld {
  FakeFilesystem disk;
  RulesFile rules;
  explicit IdleWorld(foldaway::FileDates d) {
    disk.folders["/in"] = {{file("a.pdf")}, {}};
    disk.disks["/"] = 1;
    disk.dates["/in/a.pdf"] = d;
    rules.sources = {"/in"};
    rules.rules = {rule("PDFs", "/out", {"pdf"})};
  }
  Decision plan_one(std::chrono::system_clock::time_point now = kNoon) const {
    FixedClock clock(now);
    const Plan plan = Planner(disk, clock).plan(rules);
    EXPECT_EQ(plan.decisions.size(), 1u);
    return plan.decisions.at(0);
  }
};

}  // namespace

TEST(PlannerIdle, MatchingFileThatIsTooNewWaits) {
  IdleWorld world(dates(hours(2), hours(2)));  // default idle time: 24 hours

  const Decision d = world.plan_one();

  EXPECT_EQ(d.skip, SkipReason::not_idle_yet);
  EXPECT_EQ(d.rule_name, "PDFs");
  EXPECT_TRUE(d.destination.empty());
  EXPECT_EQ(d.detail, "22 hours left, counted from when it was added");
}

TEST(PlannerIdle, ChangedLaterThanAddedCounts) {
  IdleWorld world(dates(hours(30), hours(3)));

  const Decision d = world.plan_one();

  EXPECT_EQ(d.skip, SkipReason::not_idle_yet);
  EXPECT_EQ(d.detail, "21 hours left, counted from when it was last changed");
}

TEST(PlannerIdle, LastOpenedLaterThanTheOthersCounts) {
  IdleWorld world(dates(hours(30), hours(30), hours(1)));

  const Decision d = world.plan_one();

  EXPECT_EQ(d.skip, SkipReason::not_idle_yet);
  EXPECT_EQ(d.detail, "23 hours left, counted from when it was last opened");
}

TEST(PlannerIdle, MissingLastOpenedIsNotAnErrorAndTheOtherTwoDecide) {
  IdleWorld world(dates(hours(30), hours(25)));

  const Decision d = world.plan_one();

  EXPECT_TRUE(d.moves());
  EXPECT_EQ(d.destination, fs::path("/out/a.pdf"));
}

TEST(PlannerIdle, MissingAddedDateLeavesModifiedToDecide) {
  IdleWorld world(dates(std::nullopt, hours(4)));

  const Decision d = world.plan_one();

  EXPECT_EQ(d.skip, SkipReason::not_idle_yet);
  EXPECT_EQ(d.detail, "20 hours left, counted from when it was last changed");
}

TEST(PlannerIdle, LastOpenedThatTiesAnotherDateIsNotNamed) {
  // For a file it has no record of, Spotlight can answer with the modified date; that must not be called an open.
  IdleWorld world(dates(hours(30), hours(3), hours(3)));

  const Decision d = world.plan_one();

  EXPECT_EQ(d.detail, "21 hours left, counted from when it was last changed");
}

TEST(PlannerIdle, LastOpenedEarlierThanTheOthersIsNotNamed) {
  IdleWorld world(dates(hours(2), hours(5), hours(10)));

  const Decision d = world.plan_one();

  EXPECT_EQ(d.detail, "22 hours left, counted from when it was added");
}

TEST(PlannerIdle, TheTopLevelIdleTimeReplacesTheDefault) {
  IdleWorld world(dates(hours(3), hours(3)));
  world.rules.idle_hours = 2;

  EXPECT_TRUE(world.plan_one().moves());
}

TEST(PlannerIdle, ARulesOwnIdleTimeWinsOverTheTopLevelOne) {
  IdleWorld world(dates(hours(30), hours(30)));
  world.rules.idle_hours = 1;
  world.rules.rules[0].idle_hours = 48;

  const Decision d = world.plan_one();

  EXPECT_EQ(d.skip, SkipReason::not_idle_yet);
  EXPECT_EQ(d.detail, "18 hours left, counted from when it was added");
}

TEST(PlannerIdle, ARulesOwnIdleTimeCanBeShorterThanTheTopLevelOne) {
  IdleWorld world(dates(hours(3), hours(3)));
  world.rules.idle_hours = 48;
  world.rules.rules[0].idle_hours = 2;

  EXPECT_TRUE(world.plan_one().moves());
}

TEST(PlannerIdle, ExactlyTheIdleTimeAgoIsIdle) {
  IdleWorld world(dates(hours(24), hours(24)));

  EXPECT_TRUE(world.plan_one().moves());
}

TEST(PlannerIdle, OneSecondShortOfTheIdleTimeWaitsAMinute) {
  IdleWorld world(dates(hours(24), hours(24)));

  const Decision d = world.plan_one(kNoon - seconds(1));

  EXPECT_EQ(d.skip, SkipReason::not_idle_yet);
  EXPECT_EQ(d.detail, "1 minute left, counted from when it was added");
}

TEST(PlannerIdle, IdleTimeZeroMovesAFileAddedJustNow) {
  IdleWorld world(dates(hours(0), hours(0)));
  world.rules.idle_hours = 0;

  EXPECT_TRUE(world.plan_one().moves());
}

TEST(PlannerIdle, ALongWaitIsShownInDaysAndHours) {
  IdleWorld world(dates(hours(1), hours(1)));
  world.rules.rules[0].idle_hours = 168;

  EXPECT_EQ(world.plan_one().detail, "6 days 23 hours left, counted from when it was added");
}

TEST(PlannerIdle, AHugeIdleTimeWaitsWithoutOverflowing) {
  IdleWorld world(dates(hours(1), hours(1)));
  world.rules.idle_hours = std::numeric_limits<std::int64_t>::max();

  EXPECT_EQ(world.plan_one().skip, SkipReason::not_idle_yet);
}

TEST(PlannerIdle, AMatchingFileThatIsNotIdleWaitsAndDoesNotFallThroughToALaterRule) {
  IdleWorld world(dates(hours(30), hours(30)));
  world.rules.rules[0].idle_hours = 48;
  Rule everything;  // matches every file and would move it at once
  everything.name = "Everything";
  everything.destination = "/other";
  everything.idle_hours = 0;
  world.rules.rules.push_back(everything);

  const Decision d = world.plan_one();

  EXPECT_EQ(d.skip, SkipReason::not_idle_yet);
  EXPECT_EQ(d.rule_name, "PDFs");
  EXPECT_TRUE(d.destination.empty());
}

TEST(PlannerIdle, AWaitingFileDoesNotTakeTheNameOfOneThatMoves) {
  // /a/a.pdf is listed first but waits, so /b/a.pdf, which moves, keeps the plain name.
  FakeFilesystem disk;
  disk.folders["/a"] = {{file("a.pdf")}, {}};
  disk.folders["/b"] = {{file("a.pdf")}, {}};
  disk.disks["/"] = 1;
  disk.dates["/a/a.pdf"] = dates(hours(1), hours(1));
  RulesFile rules;
  rules.sources = {"/a", "/b"};
  rules.rules = {rule("PDFs", "/out", {"pdf"})};
  FixedClock clock(kNoon);

  const Plan plan = Planner(disk, clock).plan(rules);

  ASSERT_EQ(plan.decisions.size(), 2u);
  EXPECT_EQ(plan.decisions[0].skip, SkipReason::not_idle_yet);
  EXPECT_EQ(plan.decisions[1].destination, fs::path("/out/a.pdf"));
}

TEST(PlannerIdle, AFileWhoseDatesCannotBeReadIsLeftAlone) {
  IdleWorld world(dates(hours(30), hours(30)));
  world.disk.unreadable = {"/in/a.pdf"};

  const Decision d = world.plan_one();

  EXPECT_EQ(d.skip, SkipReason::unreadable_file);
  EXPECT_EQ(d.rule_name, "PDFs");
}

TEST(PlannerIdle, AFileNoRuleMatchesIsNotAskedForItsDates) {
  IdleWorld world(dates(hours(1), hours(1)));
  world.rules.rules = {rule("Images", "/out", {"png"})};
  world.disk.unreadable = {"/in/a.pdf"};

  EXPECT_EQ(world.plan_one().skip, SkipReason::no_matching_rule);
}

TEST(PlannerIdle, IdleTimeZeroMovesAFileEvenWithADateInTheFuture) {
  IdleWorld world(dates(hours(1), hours(-24 * 365)));  // modified a year from now, as a bad archive can leave it
  world.rules.rules[0].idle_hours = 0;

  EXPECT_TRUE(world.plan_one().moves());
}

TEST(PlannerIdle, LastOpenedLessThanASecondAfterAddedIsNotNamed) {
  // Spotlight's dates are rounded differently from the disk's, so one moment can arrive a little apart.
  foldaway::FileDates d = dates(hours(2), hours(5));
  d.last_opened = *d.added + std::chrono::milliseconds(500);
  IdleWorld world(d);

  // The wait runs from the open (22 hours and half a second, rounded up), but the words name the added date.
  EXPECT_EQ(world.plan_one().detail, "22 hours 1 minute left, counted from when it was added");
}

TEST(PlannerIdle, AnOpenLessThanASecondAfterAddedStillDelaysTheMove) {
  foldaway::FileDates d = dates(hours(24), hours(30));
  d.last_opened = *d.added + std::chrono::milliseconds(500);
  IdleWorld world(d);

  const Decision decision = world.plan_one();  // exactly 24 hours after added, half a second short after the open

  EXPECT_EQ(decision.skip, SkipReason::not_idle_yet);
  EXPECT_EQ(decision.detail, "1 minute left, counted from when it was added");
}

TEST(PlannerIdle, AWaitOfADayOrMoreRoundsUpToTheHour) {
  IdleWorld world(dates(hours(24), hours(24)));
  world.rules.idle_hours = 48;

  // 24 hours 30 minutes left.
  EXPECT_EQ(world.plan_one(kNoon - std::chrono::minutes(30)).detail,
            "1 day 1 hour left, counted from when it was added");
}

TEST(PlannerIdle, AModifiedDateInTheFutureIsFlaggedAndNeverMoves) {
  IdleWorld world(dates(hours(30), hours(-24 * 365)));  // as a bad archive can leave it

  const Decision d = world.plan_one();

  EXPECT_EQ(d.skip, SkipReason::date_in_future);
  EXPECT_EQ(d.rule_name, "PDFs");
  EXPECT_TRUE(d.destination.empty());
  EXPECT_EQ(d.detail, "when it was last changed");
}

TEST(PlannerIdle, ALastOpenedDateInTheFutureIsFlagged) {
  IdleWorld world(dates(hours(30), hours(30), hours(-48)));

  const Decision d = world.plan_one();

  EXPECT_EQ(d.skip, SkipReason::date_in_future);
  EXPECT_EQ(d.detail, "when it was last opened");
}

TEST(PlannerIdle, ADateAMinuteAheadJustWaits) {
  // A file written while the Plan is being made can carry a date a moment after the Plan's time.
  IdleWorld world(dates(hours(30), hours(0)));
  world.disk.dates["/in/a.pdf"].modified = kNoon + std::chrono::minutes(1);

  const Decision d = world.plan_one();

  EXPECT_EQ(d.skip, SkipReason::not_idle_yet);
  EXPECT_EQ(d.detail, "1 day 1 hour left, counted from when it was last changed");
}

TEST(PlannerIdle, IdleTimeZeroStillMovesAFileWithAFutureDate) {
  IdleWorld world(dates(hours(30), hours(-24 * 365)));
  world.rules.idle_hours = 0;

  EXPECT_TRUE(world.plan_one().moves());
}

// Match only: for `unsorted`, which needs to know only which Rule matches.

TEST(PlannerMatchOnly, StopsAfterTheRuleMatchWithoutLookingAtDates) {
  FakeFilesystem disk;
  disk.folders["/in"] = {{file("a.pdf"), file("b.txt")}, {}};
  disk.disks["/"] = 1;
  disk.dates["/in/a.pdf"] = dates(hours(1), hours(1));  // would not be idle yet
  RulesFile rules;
  rules.sources = {"/in"};
  rules.rules = {rule("PDFs", "/out", {"pdf"})};
  FixedClock clock(kNoon);

  const Plan plan = Planner(disk, clock).plan(rules, foldaway::PlanDepth::match_only);

  EXPECT_EQ(disk.date_lookups, 0);
  ASSERT_EQ(plan.decisions.size(), 2u);
  EXPECT_EQ(plan.decisions[0].rule_name, "PDFs");
  EXPECT_FALSE(plan.decisions[0].skip.has_value());
  EXPECT_FALSE(plan.decisions[0].moves());  // knowing the Rule is not a plan to move
  EXPECT_TRUE(plan.decisions[0].destination.empty());
  EXPECT_EQ(plan.decisions[1].skip, SkipReason::no_matching_rule);
}

TEST(PlannerMatchOnly, AFullPlanStillLooksAtDates) {
  IdleWorld world(dates(hours(30), hours(30)));

  world.plan_one();

  EXPECT_EQ(world.disk.date_lookups, 1);
}

TEST(PlannerIdle, FileThatIsNotIdleYetCostsNoReadinessWait) {
  IdleWorld world(dates(hours(2), hours(2)));  // default idle time: 24 hours
  FixedClock clock(kNoon);

  const Plan plan = Planner(world.disk, clock).plan(world.rules);

  ASSERT_EQ(plan.decisions.size(), 1u);
  EXPECT_EQ(plan.decisions[0].skip, SkipReason::not_idle_yet);
  EXPECT_TRUE(clock.waits.empty());
}

TEST(PlannerIdle, IdleFileStillGetsTheReadinessCheck) {
  IdleWorld world(dates(hours(30), hours(30)));
  FixedClock clock(kNoon);
  clock.on_wait = [&] { world.disk.states["/in/a.pdf"] = {99}; };

  const Plan plan = Planner(world.disk, clock).plan(world.rules);

  ASSERT_EQ(plan.decisions.size(), 1u);
  EXPECT_EQ(plan.decisions[0].skip, SkipReason::still_downloading);
  EXPECT_EQ(clock.waits.size(), 1u);
}

TEST(PlannerSafety, OneFileThatCannotBeLookedAtIsLeftAloneAndTheRestArePlanned) {
  FakeFilesystem disk;
  FolderEntry broken{"broken.pdf", EntryKind::other, 0};
  broken.error = std::make_error_code(std::errc::io_error);
  disk.folders["/in"] = {{file("a.pdf"), broken, file("c.pdf")}, {}};
  disk.disks = {{"/in", 1}, {"/out", 1}};
  RulesFile rules;
  rules.sources = {"/in"};
  rules.rules = {rule("PDFs", "/out", {"pdf"})};
  FixedClock clock(kNoon);

  const Plan plan = Planner(disk, clock).plan(rules);

  EXPECT_TRUE(plan.problems.empty());
  ASSERT_EQ(plan.decisions.size(), 3u);
  EXPECT_TRUE(plan.decisions[0].moves());
  EXPECT_EQ(plan.decisions[1].source, fs::path("/in/broken.pdf"));
  EXPECT_EQ(plan.decisions[1].skip, SkipReason::unreadable_file);
  EXPECT_EQ(plan.decisions[1].detail, std::make_error_code(std::errc::io_error).message());
  EXPECT_TRUE(plan.decisions[2].moves());
}

TEST(PlannerSafety, ADestinationThatCannotBeCheckedHasItsOwnReasonAndIsNotPredictedFree) {
  FakeFilesystem disk;
  disk.folders["/in"] = {{file("a.pdf")}, {}};
  disk.disks = {{"/in", 1}, {"/out", 1}};
  disk.uncheckable["/out"] = std::errc::permission_denied;
  RulesFile rules;
  rules.sources = {"/in"};
  rules.rules = {rule("PDFs", "/out", {"pdf"})};
  FixedClock clock(kNoon);

  const Plan plan = Planner(disk, clock).plan(rules);

  ASSERT_EQ(plan.decisions.size(), 1u);
  EXPECT_EQ(plan.decisions[0].skip, SkipReason::destination_unchecked);
  EXPECT_EQ(plan.decisions[0].detail, std::make_error_code(std::errc::permission_denied).message());
  EXPECT_TRUE(plan.decisions[0].destination.empty());
}

TEST(PlannerSafety, ADestinationThatIsAnotherSourceFolderIsLeftAlone) {
  FakeFilesystem disk;
  disk.folders["/in"] = {{file("a.pdf")}, {}};
  disk.folders["/other"] = {};
  disk.disks = {{"/in", 1}, {"/other", 1}};
  RulesFile rules;
  rules.sources = {"/in", "/other"};
  rules.rules = {rule("PDFs", "/other", {"pdf"})};
  FixedClock clock(kNoon);

  const Plan plan = Planner(disk, clock).plan(rules);

  ASSERT_EQ(plan.decisions.size(), 1u);
  EXPECT_EQ(plan.decisions[0].skip, SkipReason::destination_is_source);
}

TEST(PlannerSafety, TheDestinationIsLookedUpOncePerLookNotOncePerFile) {
  FakeFilesystem disk;
  disk.folders["/in"] = {{file("a.pdf"), file("b.pdf"), file("c.pdf"), file("d.pdf")}, {}};
  disk.disks = {{"/in", 1}, {"/out", 1}};
  RulesFile rules;
  rules.sources = {"/in"};
  rules.rules = {rule("PDFs", "/out", {"pdf"})};
  FixedClock clock(kNoon);

  const Plan plan = Planner(disk, clock).plan(rules);

  ASSERT_EQ(plan.decisions.size(), 4u);
  for (const Decision& d : plan.decisions) EXPECT_TRUE(d.moves());
  // Once when the files are matched, and once more after the readiness wait (the folder may change during it).
  EXPECT_EQ(disk.disk_lookups["/out"], 2);
}

TEST(PlannerSafety, AnExcludedNameThatCannotBeLookedAtIsStillExcluded) {
  FakeFilesystem disk;
  FolderEntry hidden{".DS_Store", EntryKind::other, 0};
  hidden.error = std::make_error_code(std::errc::io_error);
  disk.folders["/in"] = {{hidden}, {}};
  disk.disks = {{"/in", 1}, {"/out", 1}};
  RulesFile rules;
  rules.sources = {"/in"};
  rules.rules = {rule("PDFs", "/out", {"pdf"})};
  FixedClock clock(kNoon);

  const Plan plan = Planner(disk, clock).plan(rules);

  ASSERT_EQ(plan.decisions.size(), 1u);
  EXPECT_EQ(plan.decisions[0].skip, SkipReason::excluded);
}

TEST(PlannerSafety, AFolderWhereEveryNameCountsAsTakenEndsTheNameSearch) {
  FakeFilesystem disk;
  disk.folders["/in"] = {{file("a.pdf")}, {}};
  disk.disks = {{"/in", 1}, {"/out", 1}};
  disk.every_name_taken.insert("/out");
  RulesFile rules;
  rules.sources = {"/in"};
  rules.rules = {rule("PDFs", "/out", {"pdf"})};
  FixedClock clock(kNoon);

  const Plan plan = Planner(disk, clock).plan(rules);

  ASSERT_EQ(plan.decisions.size(), 1u);
  EXPECT_EQ(plan.decisions[0].skip, SkipReason::name_collision_unresolved);
  EXPECT_FALSE(plan.decisions[0].moves());
}

TEST(PlannerReview, AFileAtThePathOfAMoveThatNeedsReviewIsLeftAloneAndTakesNoName) {
  FakeFilesystem disk;
  disk.folders["/in"] = {{file("a.pdf"), file("b.pdf")}, {}};
  disk.disks = {{"/in", 1}, {"/out", 1}};
  RulesFile rules;
  rules.sources = {"/in"};
  rules.rules = {rule("PDFs", "/out", {"pdf"})};
  FixedClock clock(kNoon);
  Planner planner(disk, clock);
  planner.hold_for_review("/in/a.pdf", "once you have looked: foldaway review resolve 3");

  const Plan plan = planner.plan(rules);

  ASSERT_EQ(plan.decisions.size(), 2u);
  EXPECT_EQ(plan.decisions[0].skip, SkipReason::needs_review);
  EXPECT_EQ(plan.decisions[0].detail, "once you have looked: foldaway review resolve 3");
  EXPECT_TRUE(plan.decisions[0].destination.empty());
  EXPECT_TRUE(plan.decisions[0].rule_name.empty());
  EXPECT_TRUE(plan.decisions[1].moves());
  EXPECT_EQ(plan.decisions[1].destination, fs::path("/out/b.pdf"));
  EXPECT_STREQ(foldaway::describe(SkipReason::needs_review), "needs review");
}

TEST(PlannerReview, TheHeldPathIsComparedAsAMacDiskComparesNames) {
  FakeFilesystem disk;
  disk.folders["/in"] = {{file("Report.PDF")}, {}};
  disk.disks = {{"/in", 1}, {"/out", 1}};
  RulesFile rules;
  rules.sources = {"/in"};
  rules.rules = {rule("PDFs", "/out", {"pdf"})};
  FixedClock clock(kNoon);
  Planner planner(disk, clock);
  planner.hold_for_review("/IN/./report.pdf", "held");

  const Plan plan = planner.plan(rules);

  ASSERT_EQ(plan.decisions.size(), 1u);
  EXPECT_EQ(plan.decisions[0].skip, SkipReason::needs_review);
}

// The Backlog cutoff (ticket 13): a file that was already idle at the cutoff (by its matching Rule's idle time) is
// left alone for good; one that was not yet idle then is tidied once it is.
TEST(PlannerBacklog, AFileAlreadyIdleAtTheCutoffIsLeftAlone) {
  IdleWorld world(dates(hours(48), hours(48)));  // 28 hours old at the cutoff; the idle time is 24
  FixedClock clock(kNoon);
  Planner planner(world.disk, clock);
  planner.leave_backlog_before(kNoon - hours(20));

  const Plan plan = planner.plan(world.rules);

  ASSERT_EQ(plan.decisions.size(), 1u);
  EXPECT_EQ(plan.decisions[0].skip, SkipReason::backlog);
  EXPECT_EQ(plan.decisions[0].rule_name, "PDFs");
  EXPECT_TRUE(plan.decisions[0].destination.empty());
  EXPECT_STREQ(foldaway::describe(SkipReason::backlog), "in the Backlog");
}

TEST(PlannerBacklog, AFileIdleExactlyAtTheCutoffIsInTheBacklog) {
  IdleWorld world(dates(hours(48), hours(48)));
  FixedClock clock(kNoon);
  Planner planner(world.disk, clock);
  planner.leave_backlog_before(kNoon - hours(24));

  EXPECT_EQ(planner.plan(world.rules).decisions.at(0).skip, SkipReason::backlog);
}

TEST(PlannerBacklog, AFileNotYetIdleAtTheCutoffMovesOnceIdle) {
  // Added 10 hours before the cutoff (not idle then, with 24 hours), and idle now.
  IdleWorld world(dates(hours(30), hours(30)));
  FixedClock clock(kNoon);
  Planner planner(world.disk, clock);
  planner.leave_backlog_before(kNoon - hours(20));

  const Decision d = planner.plan(world.rules).decisions.at(0);

  EXPECT_FALSE(d.skip.has_value());
  EXPECT_EQ(d.destination, fs::path("/out/a.pdf"));
}

TEST(PlannerBacklog, AFileNotYetIdleAtTheCutoffWaitsAsUsual) {
  // Downloaded minutes before setup: not in the Backlog, just not idle yet.
  IdleWorld world(dates(hours(1), hours(1)));
  FixedClock clock(kNoon);
  Planner planner(world.disk, clock);
  planner.leave_backlog_before(kNoon - std::chrono::minutes(50));

  EXPECT_EQ(planner.plan(world.rules).decisions.at(0).skip, SkipReason::not_idle_yet);
}

TEST(PlannerBacklog, TheMatchingRulesOwnIdleTimeDecides) {
  IdleWorld world(dates(hours(10), hours(10)));  // 5 hours old at the cutoff
  world.rules.rules[0].idle_hours = 2;
  FixedClock clock(kNoon);
  Planner planner(world.disk, clock);
  planner.leave_backlog_before(kNoon - hours(5));

  EXPECT_EQ(planner.plan(world.rules).decisions.at(0).skip, SkipReason::backlog);
}

TEST(PlannerBacklog, AChangeBeforeTheCutoffMeansItWasNotIdleThen) {
  // Added long ago but changed 5 hours before the cutoff: not idle at the cutoff, and idle now.
  IdleWorld world(dates(hours(100), hours(55)));
  FixedClock clock(kNoon);
  Planner planner(world.disk, clock);
  planner.leave_backlog_before(kNoon - hours(50));

  EXPECT_FALSE(planner.plan(world.rules).decisions.at(0).skip.has_value());
}

TEST(PlannerBacklog, AFileAddedAfterTheCutoffIsUnaffected) {
  IdleWorld world(dates(hours(30), hours(30)));
  FixedClock clock(kNoon);
  Planner planner(world.disk, clock);
  planner.leave_backlog_before(kNoon - hours(40));

  const Plan plan = planner.plan(world.rules);

  ASSERT_EQ(plan.decisions.size(), 1u);
  EXPECT_FALSE(plan.decisions[0].skip.has_value());
  EXPECT_EQ(plan.decisions[0].destination, fs::path("/out/a.pdf"));
}

TEST(PlannerBacklog, AFileAddedAtTheCutoffIsANewArrival) {
  IdleWorld world(dates(hours(30), hours(30)));
  FixedClock clock(kNoon);
  Planner planner(world.disk, clock);
  planner.leave_backlog_before(kNoon - hours(30));

  EXPECT_FALSE(planner.plan(world.rules).decisions.at(0).skip.has_value());
}

TEST(PlannerBacklog, OpeningOrChangingABacklogFileDoesNotFreeIt) {
  // Idle at the cutoff, then changed and opened after it: still the Backlog. Dates after the cutoff say nothing
  // about whether it was idle then, so they are not counted.
  IdleWorld world(dates(hours(100), hours(30), hours(28)));
  FixedClock clock(kNoon);
  Planner planner(world.disk, clock);
  planner.leave_backlog_before(kNoon - hours(50));

  EXPECT_EQ(planner.plan(world.rules).decisions.at(0).skip, SkipReason::backlog);
}

TEST(PlannerBacklog, WithoutAnAddedDateTheModifiedDateDecides) {
  IdleWorld world(dates(std::nullopt, hours(100)));
  FixedClock clock(kNoon);
  Planner planner(world.disk, clock);
  planner.leave_backlog_before(kNoon - hours(50));

  EXPECT_EQ(planner.plan(world.rules).decisions.at(0).skip, SkipReason::backlog);
}

TEST(PlannerBacklog, AnUnmatchedFileStaysUnmatched) {
  IdleWorld world(dates(hours(100), hours(100)));
  world.rules.rules = {rule("Images", "/out", {"png"})};
  FixedClock clock(kNoon);
  Planner planner(world.disk, clock);
  planner.leave_backlog_before(kNoon - hours(50));

  EXPECT_EQ(planner.plan(world.rules).decisions.at(0).skip, SkipReason::no_matching_rule);
}
