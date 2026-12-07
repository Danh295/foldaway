// The Mover's check just before each move, and the rename finding a free name, on a real temporary folder. The
// Plan is made first, then the test changes the disk, as another program could in the gap, then the Mover runs.
// Results are checked on disk and in the database the Mover wrote.
#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <variant>

#include "database.hpp"
#include "db_reader.hpp"
#include "filesystem.hpp"
#include "harness.hpp"
#include "mover.hpp"
#include "planner.hpp"
#include "session.hpp"

namespace {
namespace fs = std::filesystem;
using foldaway::SkipReason;

// The real disk, with test hooks around the changing operations: the shape the fault-injecting adapter of ticket 10
// takes. Reading calls pass straight through.
class SteeredFilesystem final : public foldaway::Filesystem {
 public:
  std::function<void(const fs::path& from, const fs::path& to)> before_rename;
  std::optional<std::errc> rename_fails_with;  // the rename reports this instead of happening
  int renames = 0;

  foldaway::FolderListing list_folder(const fs::path& folder) const override { return real_.list_folder(folder); }
  bool exists(const fs::path& path) const override { return real_.exists(path); }
  std::optional<std::uint64_t> disk_of(const fs::path& path) const override { return real_.disk_of(path); }
  std::optional<foldaway::FolderIdentity> folder_identity(const fs::path& path) const override {
    return real_.folder_identity(path);
  }
  bool blocked_by_file(const fs::path& path) const override { return real_.blocked_by_file(path); }
  std::optional<foldaway::FileState> file_state(const fs::path& path) const override { return real_.file_state(path); }
  std::function<void(const fs::path&)> after_file_dates;  // runs once the dates are read
  std::optional<foldaway::FileDates> file_dates(const fs::path& path) const override {
    auto dates = real_.file_dates(path);
    if (after_file_dates) after_file_dates(path);
    return dates;
  }
  fs::path resolved_path(const fs::path& path) const override { return real_.resolved_path(path); }
  std::error_code destination_error(const fs::path& path) const override { return real_.destination_error(path); }
  std::function<void(const fs::path& from, const fs::path& to)> after_rename;  // runs once a rename has happened
  std::function<void(const fs::path&)> before_create_folders;
  std::error_code create_folders(const fs::path& folder, std::vector<fs::path>& made) override {
    if (before_create_folders) before_create_folders(folder);
    return real_.create_folders(folder, made);
  }
  std::error_code rename_exclusive(const fs::path& from, const fs::path& to) override {
    ++renames;
    if (before_rename) before_rename(from, to);
    if (rename_fails_with) return std::make_error_code(*rename_fails_with);
    const std::error_code error = real_.rename_exclusive(from, to);
    if (!error && after_rename) after_rename(from, to);
    return error;
  }

 private:
  foldaway::RealFilesystem real_;
};

// The clock, without the readiness wait taking real time.
class QuickClock final : public foldaway::Clock {
 public:
  std::chrono::system_clock::time_point now() const override { return std::chrono::system_clock::now(); }
  void wait(std::chrono::seconds) const override {}
};

const auto kLongAgo = std::chrono::system_clock::now() - std::chrono::hours(24 * 30);

void touch(const fs::path& p, const std::string& text = "x") {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << text;
  harness::set_file_dates(p, kLongAgo, kLongAgo);
}

std::string read(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

// A Source folder, a PDFs Rule, a database, and the Planner and Mover over a SteeredFilesystem.
struct World {
  harness::Sandbox sandbox;
  SteeredFilesystem disk;
  QuickClock clock;
  foldaway::RulesFile rules;
  foldaway::Planner planner{disk, clock, std::chrono::seconds(0)};

  World() {
    rules.sources = {sandbox.downloads()};
    foldaway::Rule pdfs;
    pdfs.name = "PDFs";
    pdfs.destination = sorted();
    pdfs.extensions = {"pdf"};
    rules.rules = {pdfs};
    fs::create_directories(sandbox.data_folder());
  }
  fs::path sorted() const { return sandbox.root() / "Sorted"; }
  fs::path db_path() const { return sandbox.database_path(); }

  // The Mover comes only from a locked Session (which runs Recovery first: nothing to settle in these tests).
  foldaway::LockedSession session() {
    return std::get<foldaway::LockedSession>(foldaway::LockedSession::open(
        sandbox.root(), foldaway::LockedSession::IfNoRecord::create, foldaway::LockedSession::WhenHeld::refuse, disk,
        clock));
  }
  foldaway::RunOutcome carry_out(const foldaway::Plan& plan) {
    return session().mover().carry_out(foldaway::RunPlan{planner, plan});
  }
  foldaway::UndoOutcome undo(std::int64_t run_id) { return session().mover().undo(run_id); }
  std::vector<harness::Row> moves() const { return harness::query(db_path(), "SELECT * FROM moves ORDER BY id"); }
  std::vector<harness::Row> runs() const { return harness::query(db_path(), "SELECT * FROM runs"); }
};

}  // namespace

TEST(Mover, AFileChangedAfterPlanningIsLeftAloneAndNothingIsRecorded) {
  World world;
  touch(world.sandbox.downloads() / "report.pdf");
  const foldaway::Plan plan = world.planner.plan(world.rules);
  ASSERT_TRUE(plan.decisions.at(0).moves());

  std::ofstream(world.sandbox.downloads() / "report.pdf", std::ios::app) << "more";
  const auto outcome = world.carry_out(plan);

  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_EQ(outcome.moves[0].skip, SkipReason::still_downloading);
  EXPECT_FALSE(outcome.run_id.has_value());
  EXPECT_TRUE(fs::exists(world.sandbox.downloads() / "report.pdf"));
  EXPECT_FALSE(fs::exists(world.sorted()));
  EXPECT_EQ(world.disk.renames, 0);
  EXPECT_TRUE(world.runs().empty());
  EXPECT_TRUE(world.moves().empty());
}

TEST(Mover, AFileThatIsNoLongerIdleIsLeftAlone) {
  World world;
  touch(world.sandbox.downloads() / "report.pdf");
  const foldaway::Plan plan = world.planner.plan(world.rules);
  ASSERT_TRUE(plan.decisions.at(0).moves());

  // Its added date becomes now, with its size and modified time unchanged, so it is still settled but not idle.
  harness::set_file_dates(world.sandbox.downloads() / "report.pdf", kLongAgo, std::chrono::system_clock::now());
  const auto outcome = world.carry_out(plan);

  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_EQ(outcome.moves[0].skip, SkipReason::not_idle_yet);
  EXPECT_NE(outcome.moves[0].detail.find("left"), std::string::npos) << outcome.moves[0].detail;
  EXPECT_TRUE(fs::exists(world.sandbox.downloads() / "report.pdf"));
}

TEST(Mover, AReplacedSourceFolderStopsTheMove) {
  World world;
  touch(world.sandbox.downloads() / "report.pdf");
  const foldaway::Plan plan = world.planner.plan(world.rules);
  ASSERT_TRUE(plan.decisions.at(0).moves());

  fs::rename(world.sandbox.downloads(), world.sandbox.root() / "Downloads-old");
  touch(world.sandbox.downloads() / "report.pdf", "another file");
  const auto outcome = world.carry_out(plan);

  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_EQ(outcome.moves[0].skip, SkipReason::folder_changed);
  EXPECT_EQ(outcome.moves[0].detail, "the Source folder");
  EXPECT_EQ(read(world.sandbox.downloads() / "report.pdf"), "another file");
  EXPECT_FALSE(fs::exists(world.sorted()));
}

TEST(Mover, AReplacedDestinationFolderStopsTheMove) {
  World world;
  touch(world.sandbox.downloads() / "report.pdf");
  fs::create_directories(world.sorted());
  const foldaway::Plan plan = world.planner.plan(world.rules);
  ASSERT_TRUE(plan.decisions.at(0).moves());

  fs::rename(world.sorted(), world.sandbox.root() / "Sorted-old");
  fs::create_directories(world.sorted());
  const auto outcome = world.carry_out(plan);

  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_EQ(outcome.moves[0].skip, SkipReason::folder_changed);
  EXPECT_EQ(outcome.moves[0].detail, "the destination folder");
  EXPECT_TRUE(fs::exists(world.sandbox.downloads() / "report.pdf"));
  EXPECT_TRUE(fs::is_empty(world.sorted()));
}

TEST(Mover, ADestinationFolderSomeoneElseMadeAfterPlanningStopsTheMove) {
  World world;
  touch(world.sandbox.downloads() / "report.pdf");
  const foldaway::Plan plan = world.planner.plan(world.rules);
  ASSERT_TRUE(plan.decisions.at(0).moves());

  fs::create_directories(world.sorted());
  const auto outcome = world.carry_out(plan);

  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_EQ(outcome.moves[0].skip, SkipReason::folder_changed);
  EXPECT_TRUE(fs::exists(world.sandbox.downloads() / "report.pdf"));
}

TEST(Mover, AReplacedParentOfAMissingDestinationStopsTheMove) {
  World world;
  touch(world.sandbox.downloads() / "report.pdf");
  world.rules.rules[0].destination = world.sorted() / "PDFs";
  fs::create_directories(world.sorted());  // Sorted is there, Sorted/PDFs is not
  const foldaway::Plan plan = world.planner.plan(world.rules);
  ASSERT_TRUE(plan.decisions.at(0).moves());

  fs::rename(world.sorted(), world.sandbox.root() / "Sorted-old");
  fs::create_directories(world.sorted());
  const auto outcome = world.carry_out(plan);

  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_EQ(outcome.moves[0].skip, SkipReason::folder_changed);
  EXPECT_TRUE(fs::exists(world.sandbox.downloads() / "report.pdf"));
  EXPECT_TRUE(fs::is_empty(world.sorted()));
}

TEST(Mover, FoldersAboveADestinationThatTheRunMadeAreUsedByItsLaterMoves) {
  World world;
  foldaway::Rule texts;
  texts.name = "Texts";
  texts.destination = world.sorted();
  texts.extensions = {"txt"};
  world.rules.rules[0].destination = world.sorted() / "PDFs";
  world.rules.rules.push_back(texts);
  touch(world.sandbox.downloads() / "a.pdf");  // moves first, making Sorted and Sorted/PDFs
  touch(world.sandbox.downloads() / "b.txt");  // then goes into Sorted
  const foldaway::Plan plan = world.planner.plan(world.rules);

  const auto outcome = world.carry_out(plan);

  EXPECT_EQ(outcome.moved_count(), 2u);
  EXPECT_TRUE(fs::exists(world.sorted() / "PDFs" / "a.pdf"));
  EXPECT_TRUE(fs::exists(world.sorted() / "b.txt"));
}

TEST(Mover, AFileReplacedBeforeARetriedRenameIsLeftAlone) {
  World world;
  touch(world.sandbox.downloads() / "report.pdf", "mine");
  const foldaway::Plan plan = world.planner.plan(world.rules);
  // Before the first rename the name is taken, and the file is swapped for another under the same name, so the
  // retry must check the file again rather than move the stranger.
  world.disk.before_rename = [&](const fs::path& from, const fs::path& to) {
    if (world.disk.renames != 1) return;
    touch(to, "theirs");
    fs::rename(from, world.sandbox.root() / "mine-elsewhere.pdf");
    touch(from, "stranger");
  };

  const auto outcome = world.carry_out(plan);

  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_EQ(outcome.moves[0].skip, SkipReason::still_downloading);
  EXPECT_EQ(read(world.sandbox.downloads() / "report.pdf"), "stranger");
  EXPECT_FALSE(fs::exists(world.sorted() / "report (2).pdf"));
}

TEST(Mover, AFolderTheRunMadeItselfIsUsedByItsLaterMoves) {
  World world;
  touch(world.sandbox.downloads() / "a.pdf");
  touch(world.sandbox.downloads() / "b.pdf");
  const foldaway::Plan plan = world.planner.plan(world.rules);

  const auto outcome = world.carry_out(plan);

  EXPECT_EQ(outcome.moved_count(), 2u);
  EXPECT_TRUE(fs::exists(world.sorted() / "a.pdf"));
  EXPECT_TRUE(fs::exists(world.sorted() / "b.pdf"));
}

TEST(Mover, WhenOneMoveIsRefusedTheOthersStillHappenAndTheRefusalIsRecorded) {
  World world;
  touch(world.sandbox.downloads() / "a.pdf");
  touch(world.sandbox.downloads() / "b.pdf");
  const foldaway::Plan plan = world.planner.plan(world.rules);

  std::ofstream(world.sandbox.downloads() / "a.pdf", std::ios::app) << "more";
  const auto outcome = world.carry_out(plan);

  EXPECT_EQ(outcome.moved_count(), 1u);
  ASSERT_TRUE(outcome.run_id.has_value());
  EXPECT_TRUE(fs::exists(world.sandbox.downloads() / "a.pdf"));
  EXPECT_TRUE(fs::exists(world.sorted() / "b.pdf"));
  const auto moves = world.moves();
  ASSERT_EQ(moves.size(), 2u);
  EXPECT_EQ(moves[0].at("state"), "failed");
  EXPECT_EQ(moves[0].at("reason"), "still downloading (changed since it was checked)");
  EXPECT_NE(moves[0].at("failed_at"), "");
  EXPECT_EQ(moves[1].at("state"), "done");
  const auto runs = world.runs();
  ASSERT_EQ(runs.size(), 1u);
  EXPECT_EQ(runs[0].at("state"), "finished");
}

TEST(Mover, TheIntentRecordIsSavedBeforeTheFileIsTouched) {
  World world;
  touch(world.sandbox.downloads() / "report.pdf");
  const foldaway::Plan plan = world.planner.plan(world.rules);
  std::vector<harness::Row> seen;
  world.disk.before_rename = [&](const fs::path&, const fs::path&) {
    seen = world.moves();
  };

  world.carry_out(plan);

  ASSERT_EQ(seen.size(), 1u);
  EXPECT_EQ(seen[0].at("state"), "planned");
  EXPECT_EQ(seen[0].at("destination_path"), (world.sorted() / "report.pdf").string());
  EXPECT_EQ(harness::query(world.db_path(), "SELECT state FROM runs").at(0).at("state"), "finished");
}

TEST(Mover, ANameTakenJustBeforeTheRenameGivesTheNextCounterAndTheRecordFollows) {
  World world;
  touch(world.sandbox.downloads() / "report.pdf", "mine");
  const foldaway::Plan plan = world.planner.plan(world.rules);
  ASSERT_EQ(plan.decisions.at(0).destination, world.sorted() / "report.pdf");
  // Another program takes the name after the Plan, just before the first rename; each attempt's path is recorded
  // before that attempt.
  std::vector<std::string> recorded;
  world.disk.before_rename = [&](const fs::path&, const fs::path& to) {
    recorded.push_back(world.moves().at(0).at("destination_path"));
    EXPECT_EQ(recorded.back(), to.string());
    if (world.disk.renames == 1) touch(world.sorted() / "report.pdf", "theirs");
  };

  const auto outcome = world.carry_out(plan);

  EXPECT_EQ(outcome.moved_count(), 1u);
  EXPECT_EQ(read(world.sorted() / "report.pdf"), "theirs");
  EXPECT_EQ(read(world.sorted() / "report (2).pdf"), "mine");
  EXPECT_EQ(world.disk.renames, 2);
  const auto moves = world.moves();
  EXPECT_EQ(moves.at(0).at("destination_path"), (world.sorted() / "report (2).pdf").string());
  EXPECT_EQ(moves.at(0).at("state"), "done");
}

TEST(Mover, ARenameThatWouldCrossDisksIsLeftAloneAsADifferentDisk) {
  World world;
  touch(world.sandbox.downloads() / "report.pdf");
  const foldaway::Plan plan = world.planner.plan(world.rules);
  world.disk.rename_fails_with = std::errc::cross_device_link;

  const auto outcome = world.carry_out(plan);

  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_EQ(outcome.moves[0].skip, SkipReason::different_disk);
  EXPECT_TRUE(fs::exists(world.sandbox.downloads() / "report.pdf"));
  EXPECT_TRUE(world.runs().empty());
}

TEST(Mover, AFileThatVanishedAfterPlanningIsCalledUnreadableNotStillDownloading) {
  World world;
  touch(world.sandbox.downloads() / "report.pdf");
  const foldaway::Plan plan = world.planner.plan(world.rules);

  fs::rename(world.sandbox.downloads() / "report.pdf", world.sandbox.root() / "taken-away.pdf");
  const auto outcome = world.carry_out(plan);

  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_EQ(outcome.moves[0].skip, SkipReason::unreadable_file);
}

TEST(Mover, AFileThatChangesWhileItsDatesAreReadIsLeftAlone) {
  World world;
  touch(world.sandbox.downloads() / "report.pdf");
  const foldaway::Plan plan = world.planner.plan(world.rules);
  // The download resumes while the Mover reads the file's dates (the slow Spotlight part).
  world.disk.after_file_dates = [&](const fs::path& path) {
    std::ofstream(path, std::ios::binary | std::ios::app) << "more";
    world.disk.after_file_dates = nullptr;
  };

  const auto outcome = world.carry_out(plan);

  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_EQ(outcome.moves[0].skip, SkipReason::still_downloading);
  EXPECT_TRUE(fs::exists(world.sandbox.downloads() / "report.pdf"));
}

TEST(Mover, AFolderSomeoneElseMakesJustBeforeTheRunWouldIsNotUsed) {
  World world;
  touch(world.sandbox.downloads() / "report.pdf");
  const foldaway::Plan plan = world.planner.plan(world.rules);
  world.disk.before_create_folders = [&](const fs::path& folder) { fs::create_directories(folder); };

  const auto outcome = world.carry_out(plan);

  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_EQ(outcome.moves[0].skip, SkipReason::folder_changed);
  EXPECT_TRUE(fs::exists(world.sandbox.downloads() / "report.pdf"));
  EXPECT_TRUE(fs::is_empty(world.sorted()));
}

TEST(Mover, ADiskWithoutExclusiveRenameIsSaidPlainly) {
  World world;
  touch(world.sandbox.downloads() / "report.pdf");
  const foldaway::Plan plan = world.planner.plan(world.rules);
  world.disk.rename_fails_with = std::errc::not_supported;  // as exFAT and some network shares answer

  const auto outcome = world.carry_out(plan);

  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_EQ(outcome.moves[0].skip, SkipReason::move_failed);
  EXPECT_NE(outcome.moves[0].detail.find("cannot move a file without risking replacing another"), std::string::npos)
      << outcome.moves[0].detail;
  EXPECT_TRUE(fs::exists(world.sandbox.downloads() / "report.pdf"));
}

TEST(Mover, WhenTheRecordCannotBeWrittenMidRunItStopsAndStillReportsWhatMoved) {
  World world;
  touch(world.sandbox.downloads() / "a.pdf");
  touch(world.sandbox.downloads() / "b.pdf");
  const foldaway::Plan plan = world.planner.plan(world.rules);
  // Just before the first rename, the Moves table goes away, so marking that Move done fails.
  world.disk.before_rename = [&](const fs::path&, const fs::path&) {
    if (world.disk.renames == 1) harness::execute(world.db_path(), "DROP TABLE moves");
  };

  const auto outcome = world.carry_out(plan);

  EXPECT_FALSE(outcome.database_error.empty());
  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_TRUE(outcome.moves[0].moved());
  EXPECT_TRUE(fs::exists(world.sorted() / "a.pdf"));
  EXPECT_TRUE(fs::exists(world.sandbox.downloads() / "b.pdf"));  // not touched after the failure
  EXPECT_EQ(world.disk.renames, 1);
  EXPECT_EQ(world.runs().at(0).at("state"), "running");  // left for recovery
}

TEST(Mover, ARefusalWhoseRecordCannotBeSavedIsStillReportedWithItsReason) {
  World world;
  touch(world.sandbox.downloads() / "report.pdf");
  const foldaway::Plan plan = world.planner.plan(world.rules);
  // While the Mover reads the dates, the file changes (so it is refused) and the Moves table goes away (so saving the
  // refusal fails).
  world.disk.after_file_dates = [&](const fs::path& path) {
    std::ofstream(path, std::ios::binary | std::ios::app) << "more";
    harness::execute(world.db_path(), "DROP TABLE moves");
    world.disk.after_file_dates = nullptr;
  };

  const auto outcome = world.carry_out(plan);

  EXPECT_FALSE(outcome.database_error.empty());
  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_EQ(outcome.moves[0].skip, SkipReason::still_downloading);
  EXPECT_TRUE(fs::exists(world.sandbox.downloads() / "report.pdf"));
}

TEST(Mover, ARunWhoseMovesWereAllRefusedByTheLastCheckLeavesNoRecord) {
  World world;
  touch(world.sandbox.downloads() / "a.pdf");
  const foldaway::Plan plan = world.planner.plan(world.rules);
  std::ofstream(world.sandbox.downloads() / "a.pdf", std::ios::app) << "more";  // changed: tried again next time

  const auto outcome = world.carry_out(plan);

  EXPECT_FALSE(outcome.run_id.has_value());
  EXPECT_TRUE(world.runs().empty());
}

TEST(Mover, ARunWhereAMoveFailedIsKeptEvenThoughNothingMoved) {
  // Ticket 12 (user decision): so `status` can show why the timer moves nothing.
  World world;
  touch(world.sandbox.downloads() / "a.pdf");
  const foldaway::Plan plan = world.planner.plan(world.rules);
  world.disk.rename_fails_with = std::errc::operation_not_permitted;

  const auto outcome = world.carry_out(plan);

  EXPECT_EQ(outcome.moved_count(), 0u);
  ASSERT_TRUE(outcome.run_id.has_value());
  const auto runs = world.runs();
  ASSERT_EQ(runs.size(), 1u);
  EXPECT_EQ(runs[0].at("state"), "finished");
  EXPECT_EQ(world.moves().at(0).at("state"), "failed");
}

TEST(Mover, OnlyTheLatestRunWhereEveryMoveFailedIsKept) {
  // A file the system keeps refusing would otherwise add a Run on every timer pass, without end.
  World world;
  // Every rename of a.pdf is refused; any other file moves.
  world.disk.before_rename = [&](const fs::path& from, const fs::path&) {
    world.disk.rename_fails_with =
        from.filename() == "a.pdf" ? std::optional(std::errc::operation_not_permitted) : std::nullopt;
  };
  touch(world.sandbox.downloads() / "a.pdf");
  world.carry_out(world.planner.plan(world.rules));  // Run 1: a fails
  touch(world.sandbox.downloads() / "b.pdf");
  const auto moved = world.carry_out(world.planner.plan(world.rules));  // Run 2: b moves, a fails
  world.carry_out(world.planner.plan(world.rules));                     // Run 3: a fails
  const auto last = world.carry_out(world.planner.plan(world.rules));   // Run 4: a fails

  const auto runs = harness::query(world.db_path(), "SELECT id FROM runs ORDER BY id");
  ASSERT_EQ(runs.size(), 2u);  // the Run that moved b, and the latest failed-only one
  EXPECT_EQ(runs[0].at("id"), std::to_string(*moved.run_id));
  EXPECT_EQ(runs[1].at("id"), std::to_string(*last.run_id));
  // Run 2's failed Move of a stays with it.
  EXPECT_EQ(harness::query(world.db_path(), "SELECT * FROM moves WHERE run_id = " + std::to_string(*moved.run_id))
                .size(),
            2u);
}

TEST(Mover, APlanWithNothingToMoveOpensNoRun) {
  World world;
  touch(world.sandbox.downloads() / "notes.txt");
  const foldaway::Plan plan = world.planner.plan(world.rules);

  const auto outcome = world.carry_out(plan);

  EXPECT_TRUE(outcome.moves.empty());
  EXPECT_FALSE(outcome.run_id.has_value());
  EXPECT_TRUE(world.runs().empty());
}

TEST(Mover, ARenameWithAnUnexpectedErrorIsMarkedNeedsReviewBecauseTheFileMayHaveMoved) {
  World world;
  touch(world.sandbox.downloads() / "report.pdf");
  const foldaway::Plan plan = world.planner.plan(world.rules);
  world.disk.rename_fails_with = std::errc::io_error;  // as a network drive that timed out might answer

  const auto outcome = world.carry_out(plan);

  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_TRUE(outcome.moves[0].needs_review);
  EXPECT_FALSE(outcome.moves[0].skip.has_value());
  EXPECT_FALSE(outcome.moves[0].moved());
  ASSERT_TRUE(outcome.run_id.has_value()) << "a Move that may have happened keeps its Run";
  const auto moves = world.moves();
  ASSERT_EQ(moves.size(), 1u);
  EXPECT_EQ(moves[0].at("state"), "needs_review");
  EXPECT_NE(moves[0].at("reason").find("unexpected error"), std::string::npos) << moves[0].at("reason");
  EXPECT_EQ(world.runs().at(0).at("state"), "finished");
}

TEST(Mover, ATimedOutRenameAlsoNeedsReview) {
  World world;
  touch(world.sandbox.downloads() / "report.pdf");
  const foldaway::Plan plan = world.planner.plan(world.rules);
  world.disk.rename_fails_with = std::errc::timed_out;

  const auto outcome = world.carry_out(plan);

  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_TRUE(outcome.moves[0].needs_review);
  EXPECT_EQ(world.moves().at(0).at("state"), "needs_review");
}

TEST(Mover, EveryKnownSafeRenameErrorIsAPlainFailure) {
  // The kernel gives each of these before touching anything, so the file is certainly still where it was.
  for (const std::errc error :
       {std::errc::permission_denied, std::errc::operation_not_permitted, std::errc::no_such_file_or_directory,
        std::errc::filename_too_long, std::errc::read_only_file_system, std::errc::not_a_directory,
        std::errc::is_a_directory, std::errc::invalid_argument, std::errc::too_many_symbolic_link_levels,
        std::errc::too_many_links}) {
    World world;
    touch(world.sandbox.downloads() / "report.pdf");
    const foldaway::Plan plan = world.planner.plan(world.rules);
    world.disk.rename_fails_with = error;

    const auto outcome = world.carry_out(plan);

    ASSERT_EQ(outcome.moves.size(), 1u);
    EXPECT_FALSE(outcome.moves[0].needs_review) << std::make_error_code(error).message();
    EXPECT_EQ(outcome.moves[0].skip, SkipReason::move_failed);
    // Kept, with the Move failed, so `status` can show it (ticket 12).
    EXPECT_EQ(world.moves().at(0).at("state"), "failed");
  }
}

TEST(Mover, AnUndoRenameWithAnUnexpectedErrorIsMarkedNeedsReviewAndTheOriginalStaysDone) {
  World world;
  touch(world.sandbox.downloads() / "report.pdf");
  const auto sorted = world.carry_out(world.planner.plan(world.rules));
  ASSERT_EQ(sorted.moved_count(), 1u);
  world.disk.rename_fails_with = std::errc::io_error;

  const auto outcome = world.undo(*sorted.run_id);

  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_TRUE(outcome.moves[0].needs_review);
  ASSERT_TRUE(outcome.run_id.has_value());
  const auto moves = world.moves();
  ASSERT_EQ(moves.size(), 2u);
  EXPECT_EQ(moves[0].at("state"), "done");
  EXPECT_EQ(moves[1].at("state"), "needs_review");
  EXPECT_EQ(moves[1].at("reverses_move_id"), moves[0].at("id"));
}

TEST(Mover, TheUndoIntentRecordIsSavedBeforeTheFileIsTouched) {
  World world;
  touch(world.sandbox.downloads() / "report.pdf");
  const auto sorted = world.carry_out(world.planner.plan(world.rules));
  std::vector<harness::Row> seen;
  world.disk.before_rename = [&](const fs::path&, const fs::path&) { seen = world.moves(); };

  const auto outcome = world.undo(*sorted.run_id);

  ASSERT_EQ(seen.size(), 2u);
  EXPECT_EQ(seen[0].at("state"), "done");
  EXPECT_EQ(seen[1].at("state"), "planned");
  EXPECT_EQ(seen[1].at("destination_path"), (world.sandbox.downloads() / "report.pdf").string());
  EXPECT_TRUE(fs::exists(world.sandbox.downloads() / "report.pdf"));
  EXPECT_EQ(world.moves().at(0).at("state"), "undone");
}

TEST(Mover, AnOriginalPathTakenJustBeforeTheUndoRenameIsSkippedNotOverwritten) {
  World world;
  touch(world.sandbox.downloads() / "report.pdf", "mine");
  const auto sorted = world.carry_out(world.planner.plan(world.rules));
  world.disk.before_rename = [&](const fs::path&, const fs::path& to) { touch(to, "theirs"); };

  const auto outcome = world.undo(*sorted.run_id);

  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_EQ(outcome.moves[0].skip, foldaway::UndoSkip::original_taken);
  EXPECT_EQ(read(world.sandbox.downloads() / "report.pdf"), "theirs");
  EXPECT_EQ(read(world.sorted() / "report.pdf"), "mine");
  EXPECT_EQ(world.moves().at(0).at("state"), "done");
}

TEST(MoverSafety, ASourceFolderRemovedMidRunStopsTheRestAndSaysItIsGone) {
  World world;
  touch(world.sandbox.downloads() / "a.pdf");
  touch(world.sandbox.downloads() / "b.pdf");
  const foldaway::Plan plan = world.planner.plan(world.rules);
  world.disk.after_rename = [&](const fs::path&, const fs::path&) {
    if (world.disk.renames == 1) fs::rename(world.sandbox.downloads(), world.sandbox.root() / "Elsewhere");
  };

  const auto outcome = world.carry_out(plan);

  ASSERT_EQ(outcome.moves.size(), 2u);
  EXPECT_TRUE(outcome.moves[0].moved());
  EXPECT_EQ(outcome.moves[1].skip, SkipReason::folder_changed);
  EXPECT_EQ(outcome.moves[1].detail, "the Source folder is gone");
  EXPECT_TRUE(fs::exists(world.sandbox.root() / "Elsewhere" / "b.pdf"));
  EXPECT_EQ(world.moves().at(1).at("state"), "failed");
}

TEST(MoverSafety, ADestinationFolderRemovedMidRunStopsTheRestAndIsReported) {
  World world;
  touch(world.sandbox.downloads() / "a.pdf");
  touch(world.sandbox.downloads() / "b.pdf");
  fs::create_directories(world.sorted());
  const foldaway::Plan plan = world.planner.plan(world.rules);
  world.disk.after_rename = [&](const fs::path&, const fs::path&) {
    if (world.disk.renames == 1) fs::rename(world.sorted(), world.sandbox.root() / "Sorted-elsewhere");
  };

  const auto outcome = world.carry_out(plan);

  ASSERT_EQ(outcome.moves.size(), 2u);
  EXPECT_TRUE(outcome.moves[0].moved());
  EXPECT_EQ(outcome.moves[1].skip, SkipReason::folder_changed);
  EXPECT_EQ(outcome.moves[1].detail, "the destination folder");
  EXPECT_TRUE(fs::exists(world.sandbox.downloads() / "b.pdf"));
  EXPECT_FALSE(fs::exists(world.sorted()));  // not made again behind the user's back
}

TEST(MoverSafety, ADestinationThatBecameAnotherSourceFolderIsRefusedJustBeforeTheMove) {
  World world;
  const fs::path desktop = world.sandbox.root() / "Desktop";
  fs::create_directories(desktop);
  world.rules.sources.push_back(desktop);
  touch(world.sandbox.downloads() / "a.pdf");
  const foldaway::Plan plan = world.planner.plan(world.rules);
  ASSERT_TRUE(plan.decisions.at(0).moves());

  // ~/Sorted did not exist when planned; now it is a link to the other Source folder.
  fs::create_directory_symlink(desktop, world.sorted());
  const auto outcome = world.carry_out(plan);

  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_EQ(outcome.moves[0].skip, SkipReason::destination_is_source);
  EXPECT_TRUE(fs::exists(world.sandbox.downloads() / "a.pdf"));
}

TEST(Mover, ADestinationSpelledThroughTheDataFirmlinkIsRefusedJustBeforeTheMove) {
  World world;
  const fs::path firm = fs::path("/System/Volumes/Data") / world.sandbox.data_folder().relative_path();
  if (!fs::exists(firm)) GTEST_SKIP() << "no data volume firmlink here";
  world.rules.rules[0].destination = firm / "inbox";
  touch(world.sandbox.downloads() / "report.pdf");
  const foldaway::Plan plan = world.planner.plan(world.rules);
  ASSERT_TRUE(plan.decisions.at(0).moves());

  // Reserved only after planning, so the refusal is the Mover's own check.
  world.planner.reserve_folder(world.sandbox.data_folder());
  const auto outcome = world.carry_out(plan);

  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_EQ(outcome.moves[0].skip, SkipReason::destination_reserved);
  EXPECT_TRUE(fs::exists(world.sandbox.downloads() / "report.pdf"));
  EXPECT_FALSE(fs::exists(world.sandbox.data_folder() / "inbox"));
}
