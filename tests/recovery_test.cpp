// Recovery (ticket 10): a Run that stopped part way is settled by the next command that changes files, before any
// new work. Two layers: Mover::recover on a database set up by hand (every case of the comparison), and crash-point
// tests that run the real program, stop it at a chosen moment through the test build's fault-injecting Filesystem,
// start it again and check the disk and the record.
#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "clock.hpp"
#include "database.hpp"
#include "db_reader.hpp"
#include "filesystem.hpp"
#include "harness.hpp"
#include "mover.hpp"
#include "planner.hpp"

namespace {
namespace fs = std::filesystem;
using Found = foldaway::RecoveredMove::Found;

bool contains(const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; }

// Makes a file that arrived and last changed 30 days ago, so it is idle.
void touch(const fs::path& p, const std::string& text = "x") {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << text;
  const auto long_ago = std::chrono::system_clock::now() - std::chrono::hours(24 * 30);
  harness::set_file_dates(p, long_ago, long_ago);
}

std::string read(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

const char* kPdfRules = R"(
[[rule]]
name = "PDFs"
destination = "~/Sorted"
extensions = ["pdf"]
)";

// A database holding one Run that stopped part way, written through the Database as the Mover would, and the
// Mover's recovery over the real disk.
struct Stopped {
  harness::Sandbox sandbox;
  foldaway::RealFilesystem disk;
  foldaway::SystemClock clock;
  std::int64_t run_id = 0;
  std::vector<std::int64_t> move_ids;

  Stopped() { fs::create_directories(sandbox.data_folder()); }
  fs::path original(const std::string& name = "report.pdf") const { return sandbox.downloads() / name; }
  fs::path destination(const std::string& name = "report.pdf") const { return sandbox.root() / "Sorted" / name; }

  // Saves the intent record for files already in Downloads, as a sort Run's start does.
  void start(const std::vector<std::string>& names) {
    std::vector<foldaway::PlannedMove> planned;
    for (const std::string& name : names) {
      const auto identity = disk.file_state(original(name));
      if (!identity) throw std::runtime_error("no file " + name);
      planned.push_back({original(name), destination(name), "PDFs", "frozen", *identity, std::nullopt});
    }
    foldaway::Database database(sandbox.database_path());
    run_id = database.start_run(foldaway::RunKind::sort, clock.now(), planned, move_ids);
  }
  // Moves a file as the Mover's rename would, without recording it.
  void rename(const std::string& name = "report.pdf") {
    fs::create_directories(destination(name).parent_path());
    fs::rename(original(name), destination(name));
  }
  foldaway::RecoveryOutcome recover() {
    foldaway::Database database(sandbox.database_path());
    const foldaway::Planner planner(disk, clock);
    return foldaway::Mover(disk, clock, planner, database).recover();
  }
  std::string move_state(std::size_t i) const {
    return harness::query(sandbox.database_path(), "SELECT state FROM moves WHERE id = " +
                                                       std::to_string(move_ids.at(i)))
        .at(0)
        .at("state");
  }
  std::string run_state() const {
    return harness::query(sandbox.database_path(), "SELECT state FROM runs WHERE id = " + std::to_string(run_id))
        .at(0)
        .at("state");
  }
};

}  // namespace

TEST(Recovery, AFileStillAtItsOriginalPathUnchangedMakesTheMoveFailedAsInterrupted) {
  Stopped stopped;
  touch(stopped.original());
  stopped.start({"report.pdf"});

  const auto outcome = stopped.recover();

  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_EQ(outcome.moves[0].found, Found::not_moved);
  EXPECT_EQ(stopped.move_state(0), "failed");
  EXPECT_EQ(harness::query(stopped.sandbox.database_path(), "SELECT reason FROM moves").at(0).at("reason"),
            "interrupted");
  EXPECT_EQ(stopped.run_state(), "interrupted");
  EXPECT_TRUE(fs::exists(stopped.original()));
}

TEST(Recovery, AFileAtItsDestinationUnchangedMakesTheMoveDone) {
  Stopped stopped;
  touch(stopped.original());
  stopped.start({"report.pdf"});
  stopped.rename();

  const auto outcome = stopped.recover();

  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_EQ(outcome.moves[0].found, Found::moved);
  EXPECT_EQ(stopped.move_state(0), "done");
  EXPECT_EQ(stopped.run_state(), "interrupted");
  EXPECT_TRUE(fs::exists(stopped.destination()));
}

TEST(Recovery, AFileChangedAtItsOriginalPathNeedsReviewAndIsNotTouched) {
  Stopped stopped;
  touch(stopped.original());
  stopped.start({"report.pdf"});
  std::ofstream(stopped.original(), std::ios::app) << "more";

  const auto outcome = stopped.recover();

  ASSERT_EQ(outcome.moves.size(), 1u);
  EXPECT_EQ(outcome.moves[0].found, Found::needs_review);
  EXPECT_TRUE(outcome.any_needs_review());
  EXPECT_EQ(stopped.move_state(0), "needs_review");
  EXPECT_EQ(read(stopped.original()), "xmore");
  EXPECT_FALSE(fs::exists(stopped.destination()));
}

TEST(Recovery, AFileChangedAtItsDestinationNeedsReviewAndIsNotTouched) {
  Stopped stopped;
  touch(stopped.original());
  stopped.start({"report.pdf"});
  stopped.rename();
  std::ofstream(stopped.destination(), std::ios::app) << "more";

  const auto outcome = stopped.recover();

  EXPECT_EQ(outcome.moves.at(0).found, Found::needs_review);
  EXPECT_EQ(stopped.move_state(0), "needs_review");
  EXPECT_EQ(read(stopped.destination()), "xmore");
}

TEST(Recovery, AFileAtNeitherPathNeedsReview) {
  Stopped stopped;
  touch(stopped.original());
  stopped.start({"report.pdf"});
  fs::create_directories(stopped.sandbox.root() / "Elsewhere");
  fs::rename(stopped.original(), stopped.sandbox.root() / "Elsewhere" / "report.pdf");

  const auto outcome = stopped.recover();

  EXPECT_EQ(outcome.moves.at(0).found, Found::needs_review);
  EXPECT_FALSE(outcome.moves.at(0).detail.empty());
  EXPECT_EQ(stopped.move_state(0), "needs_review");
  EXPECT_TRUE(fs::exists(stopped.sandbox.root() / "Elsewhere" / "report.pdf"));
}

TEST(Recovery, TheSameFileAtBothPathsNeedsReview) {
  Stopped stopped;
  touch(stopped.original());
  stopped.start({"report.pdf"});
  fs::create_directories(stopped.destination().parent_path());
  fs::create_hard_link(stopped.original(), stopped.destination());  // one file, two names

  const auto outcome = stopped.recover();

  EXPECT_EQ(outcome.moves.at(0).found, Found::needs_review);
  EXPECT_EQ(stopped.move_state(0), "needs_review");
  EXPECT_TRUE(fs::exists(stopped.original()));
  EXPECT_TRUE(fs::exists(stopped.destination()));
}

TEST(Recovery, AnotherFileAtTheOriginalPathDoesNotStopAMovedFileBeingDone) {
  Stopped stopped;
  touch(stopped.original());
  stopped.start({"report.pdf"});
  stopped.rename();
  touch(stopped.original(), "a new download with the same name");

  const auto outcome = stopped.recover();

  EXPECT_EQ(outcome.moves.at(0).found, Found::moved);
  EXPECT_EQ(stopped.move_state(0), "done");
  EXPECT_EQ(read(stopped.original()), "a new download with the same name");
}

TEST(Recovery, DoneAndNeedsReviewMovesAreLeftAsTheyAre) {
  Stopped stopped;
  touch(stopped.original("a.pdf"));
  touch(stopped.original("b.pdf"));
  touch(stopped.original("c.pdf"));
  stopped.start({"a.pdf", "b.pdf", "c.pdf"});
  stopped.rename("a.pdf");
  {
    foldaway::Database database(stopped.sandbox.database_path());
    database.mark_done(stopped.move_ids[0], stopped.clock.now());
    database.mark_needs_review(stopped.move_ids[1], "the system gave an unexpected error", stopped.clock.now());
  }

  const auto outcome = stopped.recover();

  ASSERT_EQ(outcome.moves.size(), 1u);  // only the planned one
  EXPECT_EQ(outcome.moves[0].original, stopped.original("c.pdf"));
  EXPECT_EQ(stopped.move_state(0), "done");
  EXPECT_EQ(stopped.move_state(1), "needs_review");
  EXPECT_EQ(stopped.move_state(2), "failed");
  EXPECT_EQ(stopped.run_state(), "interrupted");
}

TEST(Recovery, AFinishedRunIsNotTouchedAndNothingIsReported) {
  Stopped stopped;
  touch(stopped.original());
  stopped.start({"report.pdf"});
  stopped.rename();
  {
    foldaway::Database database(stopped.sandbox.database_path());
    database.mark_done(stopped.move_ids[0], stopped.clock.now());
    database.finish_run(stopped.run_id, stopped.clock.now(), {});
  }

  const auto outcome = stopped.recover();

  EXPECT_TRUE(outcome.moves.empty());
  EXPECT_TRUE(outcome.runs_interrupted.empty());
  EXPECT_EQ(stopped.run_state(), "finished");
}

TEST(Recovery, ARunThatStoppedAfterItsLastMoveIsMarkedInterrupted) {
  Stopped stopped;
  touch(stopped.original());
  stopped.start({"report.pdf"});
  stopped.rename();
  {
    foldaway::Database database(stopped.sandbox.database_path());
    database.mark_done(stopped.move_ids[0], stopped.clock.now());
  }

  const auto outcome = stopped.recover();

  EXPECT_TRUE(outcome.moves.empty());
  ASSERT_EQ(outcome.runs_interrupted.size(), 1u);
  EXPECT_EQ(outcome.runs_interrupted[0], stopped.run_id);
  EXPECT_EQ(stopped.run_state(), "interrupted");
}

TEST(Recovery, AStoppedUndoIsLeftForItsOwnRecovery) {
  // Settling a reverse Move must also mark the Move it reverses undone; ticket 11 does that. Until then a stopped
  // undo is never touched: its reverse Move stays planned and its Run running, so undo keeps the file out.
  Stopped stopped;
  touch(stopped.original());
  stopped.start({"report.pdf"});
  stopped.rename();
  std::int64_t undo_run = 0;
  std::vector<std::int64_t> reverse_ids;
  {
    foldaway::Database database(stopped.sandbox.database_path());
    database.mark_done(stopped.move_ids[0], stopped.clock.now());
    database.finish_run(stopped.run_id, stopped.clock.now(), {});
    const auto identity = stopped.disk.file_state(stopped.destination());
    undo_run = database.start_run(foldaway::RunKind::undo, stopped.clock.now(),
                                  {{stopped.destination(), stopped.original(), "PDFs", "frozen", *identity,
                                    stopped.move_ids[0]}},
                                  reverse_ids);
  }

  const auto outcome = stopped.recover();

  EXPECT_TRUE(outcome.moves.empty());
  EXPECT_TRUE(outcome.runs_interrupted.empty());
  const auto rows = harness::query(stopped.sandbox.database_path(),
                                   "SELECT state FROM runs WHERE id = " + std::to_string(undo_run));
  EXPECT_EQ(rows.at(0).at("state"), "running");
  EXPECT_EQ(harness::query(stopped.sandbox.database_path(),
                           "SELECT state FROM moves WHERE id = " + std::to_string(reverse_ids.at(0)))
                .at(0)
                .at("state"),
            "planned");
}

// Crash points, through the real program. A Move into a folder makes its rename the only change counted: the
// fault-injecting Filesystem counts rename attempts.

TEST(CrashPoint, StoppedAfterTheIntentIsSavedTheNextRunMovesTheFileInANewRun) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf", "hello");
  sandbox.stop_before_rename(1);

  const auto stopped = sandbox.run({"run"});
  ASSERT_EQ(stopped.exit_status, 128 + 9) << stopped.out << stopped.err;
  ASSERT_TRUE(fs::exists(sandbox.downloads() / "report.pdf"));
  ASSERT_EQ(harness::query(sandbox.database_path(), "SELECT state FROM moves").at(0).at("state"), "planned");

  sandbox.clear_faults();
  const auto again = sandbox.run({"run"});

  EXPECT_EQ(again.exit_status, 0) << again.out << again.err;
  EXPECT_TRUE(contains(again.out, "Run 1 stopped part way")) << again.out;
  EXPECT_EQ(read(sandbox.root() / "Sorted" / "report.pdf"), "hello");
  const auto moves = harness::query(sandbox.database_path(), "SELECT run_id, state, reason FROM moves ORDER BY id");
  ASSERT_EQ(moves.size(), 2u);
  EXPECT_EQ(moves[0].at("state"), "failed");
  EXPECT_EQ(moves[0].at("reason"), "interrupted");
  EXPECT_EQ(moves[1].at("run_id"), "2");
  EXPECT_EQ(moves[1].at("state"), "done");
  const auto runs = harness::query(sandbox.database_path(), "SELECT state FROM runs ORDER BY id");
  EXPECT_EQ(runs.at(0).at("state"), "interrupted");
  EXPECT_EQ(runs.at(1).at("state"), "finished");
}

TEST(CrashPoint, StoppedAfterTheRenameTheMoveBecomesDoneAndTheFileIsNotMovedAgain) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf", "hello");
  sandbox.stop_after_rename(1);

  const auto stopped = sandbox.run({"run"});
  ASSERT_EQ(stopped.exit_status, 128 + 9) << stopped.out << stopped.err;
  ASSERT_TRUE(fs::exists(sandbox.root() / "Sorted" / "report.pdf"));
  ASSERT_EQ(harness::query(sandbox.database_path(), "SELECT state FROM moves").at(0).at("state"), "planned");

  sandbox.clear_faults();
  const auto again = sandbox.run({"run"});

  EXPECT_EQ(again.exit_status, 0) << again.out << again.err;
  EXPECT_TRUE(contains(again.out, "found moved")) << again.out;
  EXPECT_EQ(read(sandbox.root() / "Sorted" / "report.pdf"), "hello");
  const auto moves = harness::query(sandbox.database_path(), "SELECT state FROM moves");
  ASSERT_EQ(moves.size(), 1u);
  EXPECT_EQ(moves[0].at("state"), "done");
  EXPECT_EQ(harness::query(sandbox.database_path(), "SELECT state FROM runs").at(0).at("state"), "interrupted");
  // log shows the recovered Run as interrupted, with its undo command.
  const auto log = sandbox.run({"log"});
  EXPECT_TRUE(contains(log.out, "(interrupted)")) << log.out;
  EXPECT_TRUE(contains(log.out, "foldaway undo --run 1")) << log.out;
}

TEST(CrashPoint, StoppedAfterTheFirstMoveIsDoneTheRestIsPlannedAgain) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "a.pdf", "a");
  touch(sandbox.downloads() / "b.pdf", "b");
  sandbox.stop_before_rename(2);

  const auto stopped = sandbox.run({"run"});
  ASSERT_EQ(stopped.exit_status, 128 + 9) << stopped.out << stopped.err;
  const auto before = harness::query(sandbox.database_path(), "SELECT state FROM moves ORDER BY id");
  ASSERT_EQ(before.size(), 2u);
  ASSERT_EQ(before[0].at("state"), "done");
  ASSERT_EQ(before[1].at("state"), "planned");

  sandbox.clear_faults();
  const auto again = sandbox.run({"run"});

  EXPECT_EQ(again.exit_status, 0) << again.out << again.err;
  EXPECT_TRUE(fs::exists(sandbox.root() / "Sorted" / "a.pdf"));
  EXPECT_TRUE(fs::exists(sandbox.root() / "Sorted" / "b.pdf"));
  const auto moves = harness::query(sandbox.database_path(), "SELECT run_id, state FROM moves ORDER BY id");
  ASSERT_EQ(moves.size(), 3u);
  EXPECT_EQ(moves[0].at("state"), "done");
  EXPECT_EQ(moves[1].at("state"), "failed");
  EXPECT_EQ(moves[2].at("run_id"), "2");
  EXPECT_EQ(moves[2].at("state"), "done");
  // The settled Run's Receipt: what it moved, and the file it never got to, which Run 2 then moved.
  const auto log = sandbox.run({"log"});
  EXPECT_TRUE(contains(log.out, "moved 1 file, left 1 item alone (interrupted)\n")) << log.out;
  EXPECT_TRUE(contains(log.out, "  Left alone:\n    interrupted: 1 (b.pdf)\n")) << log.out;
}

TEST(CrashPoint, AFileAlteredBetweenPlanningAndMovingThenStoppedNeedsReviewAndIsLeftAlone) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf", "hello");
  sandbox.alter_before_rename(1);
  sandbox.stop_before_rename(1);

  const auto stopped = sandbox.run({"run"});
  ASSERT_EQ(stopped.exit_status, 128 + 9) << stopped.out << stopped.err;

  sandbox.clear_faults();
  const auto again = sandbox.run({"run"});

  EXPECT_EQ(again.exit_status, 1) << again.out << again.err;  // a manual run exits 1 when a Move needs review
  EXPECT_TRUE(contains(again.out, "needs review")) << again.out;
  const auto moves = harness::query(sandbox.database_path(), "SELECT state FROM moves ORDER BY id");
  ASSERT_GE(moves.size(), 1u);
  EXPECT_EQ(moves[0].at("state"), "needs_review");
  // The file is never touched by recovery; the altered file is no longer idle, so the scan leaves it too.
  EXPECT_EQ(read(sandbox.downloads() / "report.pdf"), "hello!");
  EXPECT_FALSE(fs::exists(sandbox.root() / "Sorted" / "report.pdf"));
}

TEST(CrashPoint, AScheduledRunRecoversAndExitsZeroEvenWhenAMoveNeedsReview) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf", "hello");
  sandbox.alter_before_rename(1);
  sandbox.stop_before_rename(1);
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 128 + 9);

  sandbox.clear_faults();
  const auto again = sandbox.run({"run", "--scheduled"});

  EXPECT_EQ(again.exit_status, 0) << again.out << again.err;
  EXPECT_EQ(harness::query(sandbox.database_path(), "SELECT state FROM moves").at(0).at("state"), "needs_review");
}

TEST(CrashPoint, TheAlterHookChangesTheFileJustBeforeItsRename) {
  // Without a stop, the alteration lands after the Mover's last check: the accepted race gap (ticket 09). Recovery
  // is not involved; this checks the hook alone changes the file.
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf", "hello");
  sandbox.alter_before_rename(1);

  const auto result = sandbox.run({"run"});

  EXPECT_EQ(result.exit_status, 0) << result.out << result.err;
  EXPECT_EQ(read(sandbox.root() / "Sorted" / "report.pdf"), "hello!");
}

TEST(CrashPoint, UndoRecoversFirstSoAStoppedRunCanBeUndone) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf", "hello");
  sandbox.stop_after_rename(1);
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 128 + 9);

  sandbox.clear_faults();
  const auto undo = sandbox.run({"undo"});

  EXPECT_EQ(undo.exit_status, 0) << undo.out << undo.err;
  EXPECT_EQ(read(sandbox.downloads() / "report.pdf"), "hello");
  EXPECT_FALSE(fs::exists(sandbox.root() / "Sorted" / "report.pdf"));
  const auto moves = harness::query(sandbox.database_path(), "SELECT state FROM moves ORDER BY id");
  ASSERT_EQ(moves.size(), 2u);
  EXPECT_EQ(moves[0].at("state"), "undone");
  EXPECT_EQ(moves[1].at("state"), "done");
}

TEST(CrashPoint, WhenRecoveryCannotWriteTheRecordNothingNewStarts) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf", "hello");
  sandbox.stop_before_rename(1);
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 128 + 9);

  sandbox.clear_faults();
  fs::permissions(sandbox.database_path(), fs::perms::owner_read);
  const auto again = sandbox.run({"run"});
  fs::permissions(sandbox.database_path(), fs::perms::owner_read | fs::perms::owner_write);

  EXPECT_EQ(again.exit_status, 1) << again.out << again.err;
  EXPECT_TRUE(contains(again.err, "a Run that stopped part way could not be settled")) << again.err;
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "report.pdf"));
  EXPECT_FALSE(fs::exists(sandbox.root() / "Sorted" / "report.pdf"));
  EXPECT_EQ(harness::query(sandbox.database_path(), "SELECT state FROM moves").at(0).at("state"), "planned");
  EXPECT_EQ(harness::query(sandbox.database_path(), "SELECT count(*) AS n FROM runs").at(0).at("n"), "1");
}

TEST(CrashPoint, ADryRunDoesNotRecover) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf", "hello");
  sandbox.stop_after_rename(1);
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 128 + 9);

  sandbox.clear_faults();
  const auto dry = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(dry.exit_status, 0) << dry.out << dry.err;
  EXPECT_EQ(harness::query(sandbox.database_path(), "SELECT state FROM moves").at(0).at("state"), "planned");
}
