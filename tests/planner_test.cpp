// The Planner with a made-up disk and a fixed clock: cases that are hard to stage on a real disk.
#include <gtest/gtest.h>

#include <chrono>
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

  FolderListing list_folder(const fs::path& folder) const override {
    auto it = folders.find(folder);
    if (it == folders.end()) return {{}, std::make_error_code(std::errc::no_such_file_or_directory)};
    return it->second;
  }
  bool exists(const fs::path& path) const override {
    if (taken.contains(path)) return true;
    auto it = folders.find(path.parent_path());
    if (it == folders.end()) return false;
    for (const FolderEntry& e : it->second.entries) {
      if (e.name == path.filename().string()) return true;
    }
    return false;
  }
  std::optional<std::uint64_t> disk_of(const fs::path& path) const override {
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

  ASSERT_EQ(plan.decisions.size(), 4u);  // sorted by name
  EXPECT_EQ(plan.decisions[0].destination, fs::path("/out/.env (2)"));
  EXPECT_EQ(plan.decisions[1].destination, fs::path("/out/README (2)"));
  EXPECT_EQ(plan.decisions[2].destination, fs::path("/out/archive.tar (2).gz"));
  EXPECT_EQ(plan.decisions[3].destination, fs::path("/out/notes. (2)"));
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
  EXPECT_EQ(plan.decisions[0].skip, SkipReason::still_downloading);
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
