// `foldaway review resolve <id>` (ticket 11), through the real program: a person closes a needs-review Move. It never
// touches a file, and it says whether the Move it settles makes an earlier Run undoable again.
#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "db_reader.hpp"
#include "harness.hpp"

namespace {
namespace fs = std::filesystem;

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

class ReviewTest : public ::testing::Test {
 protected:
  void SetUp() override { sandbox.write_rules(kPdfRules); }
  fs::path downloads() const { return sandbox.downloads(); }
  fs::path sorted() const { return sandbox.root() / "Sorted"; }
  std::string field(const std::string& column, int move_id) const {
    return harness::query(sandbox.database_path(),
                          "SELECT coalesce(" + column + ", '') AS v FROM moves WHERE id = " + std::to_string(move_id))
        .at(0)
        .at("v");
  }
  // Run 2: an undo of Run 1 whose reverse Move of every file needs review (as after an unexpected rename error), so
  // each file may already be back. The files themselves are still where Run 1 put them, unchanged.
  void reverse_needs_review() const {
    harness::execute(sandbox.database_path(),
                     "INSERT INTO runs (id, kind, state, started_at) VALUES (2, 'undo', 'finished', 0);"
                     "INSERT INTO moves (run_id, original_path, destination_path, rule_name, rule_frozen, disk, "
                     "inode, size_bytes, modified_seconds, modified_nanoseconds, state, reason, planned_at, "
                     "needs_review_at, reverses_move_id) SELECT 2, destination_path, original_path, rule_name, "
                     "rule_frozen, disk, inode, size_bytes, modified_seconds, modified_nanoseconds, 'needs_review', "
                     "'the system gave an unexpected error', 0, 0, id FROM moves WHERE run_id = 1;");
  }

  harness::Sandbox sandbox;
};

}  // namespace

TEST_F(ReviewTest, ResolvingAMoveMarksItResolvedAndTouchesNoFile) {
  // The sort Run's Move needs review: the file was altered, then the program stopped before the rename.
  touch(downloads() / "report.pdf", "hello");
  sandbox.alter_before_rename(1);
  sandbox.stop_before_rename(1);
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 128 + 9);
  sandbox.clear_faults();
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 1);
  ASSERT_EQ(field("state", 1), "needs_review");

  const auto resolved = sandbox.run({"review", "resolve", "1"});

  EXPECT_EQ(resolved.exit_status, 0) << resolved.out << resolved.err;
  EXPECT_TRUE(contains(resolved.out, "Move 1 (report.pdf) is marked resolved. No file was touched.\n"))
      << resolved.out;
  // A sort Run's Move that was never recorded as moved does not become undoable.
  EXPECT_TRUE(contains(resolved.out, "It is not undoable")) << resolved.out;
  EXPECT_EQ(field("state", 1), "needs_review");  // its history stays: it needed review, and a person resolved it
  EXPECT_FALSE(field("resolved_at", 1).empty());
  EXPECT_EQ(read(downloads() / "report.pdf"), "hello!");
  EXPECT_FALSE(fs::exists(sorted() / "report.pdf"));
}

TEST_F(ReviewTest, ResolvingAReverseMoveMakesTheMoveItReversesUndoableAgainByBareUndo) {
  touch(downloads() / "report.pdf", "hello");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  reverse_needs_review();
  const auto before = sandbox.run({"undo"});
  ASSERT_TRUE(contains(before.out, "Nothing to undo")) << before.out;  // kept out while it needs review

  const auto resolved = sandbox.run({"review", "resolve", "2"});

  EXPECT_EQ(resolved.exit_status, 0) << resolved.out << resolved.err;
  EXPECT_TRUE(contains(resolved.out, "Move 2 (report.pdf) is marked resolved. No file was touched.\n"))
      << resolved.out;
  EXPECT_TRUE(contains(resolved.out, "undoable again")) << resolved.out;
  EXPECT_TRUE(contains(resolved.out, "\"foldaway undo --run 1\"")) << resolved.out;
  EXPECT_TRUE(fs::exists(sorted() / "report.pdf"));  // resolving moved nothing

  const auto undo = sandbox.run({"undo"});
  EXPECT_EQ(undo.exit_status, 0) << undo.out << undo.err;
  EXPECT_EQ(read(downloads() / "report.pdf"), "hello");
  EXPECT_EQ(field("state", 1), "undone");
}

TEST_F(ReviewTest, ResolvingAReverseMoveMakesTheMoveItReversesUndoableAgainByRunNumber) {
  touch(downloads() / "report.pdf", "hello");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  reverse_needs_review();
  const auto before = sandbox.run({"undo", "--run", "1"});
  ASSERT_EQ(before.exit_status, 1) << before.out;
  ASSERT_TRUE(contains(before.out, "an earlier undo of it stopped or needs review")) << before.out;

  ASSERT_EQ(sandbox.run({"review", "resolve", "2"}).exit_status, 0);
  const auto undo = sandbox.run({"undo", "--run", "1"});

  EXPECT_EQ(undo.exit_status, 0) << undo.out << undo.err;
  EXPECT_EQ(read(downloads() / "report.pdf"), "hello");
}

TEST_F(ReviewTest, AResolvedSortMoveIsNoLongerListedByUndo) {
  touch(downloads() / "a.pdf");
  touch(downloads() / "b.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  harness::execute(sandbox.database_path(),
                   "UPDATE moves SET state = 'needs_review', reason = 'the system gave an unexpected error', "
                   "needs_review_at = 0 WHERE original_path LIKE '%b.pdf';");
  ASSERT_EQ(sandbox.run({"review", "resolve", "2"}).exit_status, 0);

  const auto undo = sandbox.run({"undo", "--run", "1"});

  EXPECT_EQ(undo.exit_status, 0) << undo.out << undo.err;
  EXPECT_FALSE(contains(undo.out, "b.pdf")) << undo.out;
  EXPECT_TRUE(fs::exists(downloads() / "a.pdf"));
  EXPECT_TRUE(fs::exists(sorted() / "b.pdf"));  // never moved back: it was not recorded as moved
}

TEST_F(ReviewTest, LogNamesEachMoveThatNeedsReviewWithTheCommandToResolveIt) {
  touch(downloads() / "a.pdf");
  touch(downloads() / "b.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  harness::execute(sandbox.database_path(),
                   "UPDATE moves SET state = 'needs_review', reason = 'the system gave an unexpected error', "
                   "needs_review_at = 0;");

  const auto log = sandbox.run({"log"});
  EXPECT_TRUE(contains(log.out, "Needs review: 2 files")) << log.out;
  EXPECT_TRUE(contains(log.out, "foldaway review resolve 1")) << log.out;
  EXPECT_TRUE(contains(log.out, "foldaway review resolve 2")) << log.out;

  ASSERT_EQ(sandbox.run({"review", "resolve", "1"}).exit_status, 0);
  const auto after = sandbox.run({"log"});
  EXPECT_TRUE(contains(after.out, "Needs review: 1 file")) << after.out;
  EXPECT_FALSE(contains(after.out, "foldaway review resolve 1")) << after.out;
  EXPECT_TRUE(contains(after.out, "Resolved after review: 1 file")) << after.out;
}

TEST_F(ReviewTest, RecoveryNamesTheCommandToResolveAMoveItFlags) {
  touch(downloads() / "report.pdf", "hello");
  sandbox.alter_before_rename(1);
  sandbox.stop_before_rename(1);
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 128 + 9);
  sandbox.clear_faults();

  const auto again = sandbox.run({"run"});

  EXPECT_TRUE(contains(again.out, "foldaway review resolve 1")) << again.out;
}

TEST_F(ReviewTest, ResolvingWithNoDatabaseSaysThereIsNoSuchMoveAndMakesNothing) {
  const auto result = sandbox.run({"review", "resolve", "5"});

  EXPECT_EQ(result.exit_status, 1);
  EXPECT_TRUE(contains(result.err, "There is no Move 5.")) << result.err;
  EXPECT_FALSE(fs::exists(sandbox.data_folder()));
}

TEST_F(ReviewTest, ResolvingAMoveThatDoesNotExistFails) {
  touch(downloads() / "report.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);

  const auto result = sandbox.run({"review", "resolve", "9"});

  EXPECT_EQ(result.exit_status, 1);
  EXPECT_TRUE(contains(result.err, "There is no Move 9.")) << result.err;
}

TEST_F(ReviewTest, ResolvingAMoveThatDoesNotNeedReviewFailsAndChangesNothing) {
  touch(downloads() / "report.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);

  const auto result = sandbox.run({"review", "resolve", "1"});

  EXPECT_EQ(result.exit_status, 1);
  EXPECT_TRUE(contains(result.err, "Move 1 does not need review (it is done).")) << result.err;
  EXPECT_TRUE(field("resolved_at", 1).empty());
}

TEST_F(ReviewTest, ResolvingAMoveStillPlannedSaysTheNextCommandSettlesIt) {
  touch(downloads() / "report.pdf");
  sandbox.stop_before_rename(1);
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 128 + 9);
  sandbox.clear_faults();

  const auto result = sandbox.run({"review", "resolve", "1"});

  EXPECT_EQ(result.exit_status, 1);
  EXPECT_TRUE(contains(result.err, "Move 1 does not need review (it is planned")) << result.err;
  EXPECT_TRUE(contains(result.err, "the next \"foldaway run\" or \"foldaway undo\" settles it")) << result.err;
  EXPECT_EQ(field("state", 1), "planned");
}

TEST_F(ReviewTest, ResolvingTwiceSaysItIsAlreadyResolved) {
  touch(downloads() / "report.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  harness::execute(sandbox.database_path(),
                   "UPDATE moves SET state = 'needs_review', reason = 'x', needs_review_at = 0;");
  ASSERT_EQ(sandbox.run({"review", "resolve", "1"}).exit_status, 0);
  const std::string first = field("resolved_at", 1);

  const auto again = sandbox.run({"review", "resolve", "1"});

  EXPECT_EQ(again.exit_status, 0) << again.out << again.err;
  EXPECT_TRUE(contains(again.out, "Move 1 is already resolved.")) << again.out;
  EXPECT_EQ(field("resolved_at", 1), first);
}

TEST_F(ReviewTest, ARunLeavesAloneAFileAtThePathOfAMoveThatNeedsReviewUntilItIsResolved) {
  // A stopped Run's Move, flagged needs review by hand, of a file that is still in Downloads and idle: only the
  // needs-review hold keeps it from moving.
  touch(downloads() / "report.pdf", "hello");
  sandbox.stop_before_rename(1);
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 128 + 9);
  sandbox.clear_faults();
  harness::execute(sandbox.database_path(),
                   "UPDATE moves SET state = 'needs_review', reason = 'x', needs_review_at = 0;"
                   "UPDATE runs SET state = 'interrupted';");

  const auto dry = sandbox.run({"run", "--dry-run"});
  EXPECT_TRUE(contains(dry.out, "report.pdf: left alone, needs review (once you have looked: foldaway review "
                                "resolve 1)\n"))
      << dry.out;
  const auto held = sandbox.run({"run"});
  EXPECT_EQ(held.exit_status, 0) << held.out << held.err;
  EXPECT_TRUE(contains(held.out, "report.pdf: left alone, needs review")) << held.out;
  EXPECT_TRUE(fs::exists(downloads() / "report.pdf"));
  EXPECT_FALSE(fs::exists(sorted() / "report.pdf"));

  ASSERT_EQ(sandbox.run({"review", "resolve", "1"}).exit_status, 0);
  const auto after = sandbox.run({"run"});

  EXPECT_EQ(after.exit_status, 0) << after.out << after.err;
  EXPECT_EQ(read(sorted() / "report.pdf"), "hello");
}

TEST_F(ReviewTest, AMoveRecoveryFlagsHoldsItsFileInTheSameRun) {
  // The same file at both paths (a hard link): recovery cannot tell, so it flags the Move. The name in Downloads is
  // idle and unchanged, so without the hold the same Run would move it as "report (2).pdf".
  touch(downloads() / "report.pdf", "hello");
  sandbox.stop_before_rename(1);
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 128 + 9);
  sandbox.clear_faults();
  fs::create_directories(sorted());
  fs::create_hard_link(downloads() / "report.pdf", sorted() / "report.pdf");

  const auto again = sandbox.run({"run"});

  EXPECT_EQ(again.exit_status, 1) << again.out << again.err;  // a manual run exits 1 when recovery flags a Move
  EXPECT_TRUE(contains(again.out, "report.pdf: left alone, needs review")) << again.out;
  EXPECT_TRUE(fs::exists(downloads() / "report.pdf"));
  EXPECT_FALSE(fs::exists(sorted() / "report (2).pdf"));
}

TEST_F(ReviewTest, TheDryRunStillPrintsThePlanWhenTheDatabaseCannotBeRead) {
  touch(downloads() / "report.pdf");
  fs::create_directories(sandbox.data_folder());
  harness::execute(sandbox.database_path(), "PRAGMA user_version = 99");  // made by a newer foldaway

  const auto dry = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(dry.exit_status, 0) << dry.out << dry.err;
  EXPECT_TRUE(contains(dry.out, "1 file would move")) << dry.out;
  EXPECT_TRUE(contains(dry.err, "may show them moving")) << dry.err;
}

TEST_F(ReviewTest, TheDryRunWithNoDatabaseMakesNone) {
  touch(downloads() / "report.pdf");

  const auto dry = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(dry.exit_status, 0) << dry.out << dry.err;
  EXPECT_TRUE(contains(dry.out, "1 file would move")) << dry.out;
  EXPECT_FALSE(fs::exists(sandbox.data_folder()));
}
