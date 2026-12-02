// `foldaway why <path or name>` (ticket 15), through the real program: which Rule (or Learned rule) moved a file, in
// which Run and when, found by its current or original name; or, for a file still in a Source folder, the Skip reason
// a fresh Plan gives it. It only reads: no Lock, no recovery, never a database made.
#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include "db_reader.hpp"
#include "harness.hpp"
#include "lock.hpp"

namespace {
namespace fs = std::filesystem;

bool contains(const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; }

// Makes a file that arrived and last changed this many hours ago (30 days by default, so it is idle).
void touch(const fs::path& p, const std::string& text = "x", int hours_ago = 24 * 30) {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << text;
  const auto then = std::chrono::system_clock::now() - std::chrono::hours(hours_ago);
  harness::set_file_dates(p, then, then);
}

const char* kPdfRules = R"(
[[rule]]
name = "PDFs"
destination = "~/Sorted/PDFs"
extensions = ["pdf"]
)";

struct WhyTest : ::testing::Test {
  harness::Sandbox sandbox;
  fs::path downloads() const { return sandbox.downloads(); }
  fs::path pdfs() const { return sandbox.root() / "Sorted" / "PDFs"; }
  fs::path docs() const { return sandbox.root() / "Docs"; }
  std::vector<harness::Row> rows(const std::string& sql) const { return harness::query(sandbox.database_path(), sql); }
  void SetUp() override { sandbox.write_rules(kPdfRules); }
};

}  // namespace

// Moved files.

TEST_F(WhyTest, AMovedFileByItsCurrentPathNamesTheRuleAndTheRun) {
  touch(downloads() / "report.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);

  const auto why = sandbox.run({"why", (pdfs() / "report.pdf").string()});

  EXPECT_EQ(why.exit_status, 0) << why.out << why.err;
  EXPECT_TRUE(contains(why.out, "Run 1")) << why.out;
  EXPECT_TRUE(contains(why.out, "~/Downloads/report.pdf -> ~/Sorted/PDFs/report.pdf")) << why.out;
  EXPECT_TRUE(contains(why.out, "Rule \"PDFs\"")) << why.out;
}

TEST_F(WhyTest, AMovedFileIsFoundByItsOriginalPathOrItsBareName) {
  touch(downloads() / "report.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);

  const auto by_original = sandbox.run({"why", (downloads() / "report.pdf").string()});
  const auto by_name = sandbox.run({"why", "report.pdf"});
  const auto by_tilde = sandbox.run({"why", "~/Sorted/PDFs/report.pdf"});

  for (const auto& why : {by_original, by_name, by_tilde}) {
    EXPECT_EQ(why.exit_status, 0) << why.out << why.err;
    EXPECT_TRUE(contains(why.out, "Run 1")) << why.out;
    EXPECT_TRUE(contains(why.out, "Rule \"PDFs\"")) << why.out;
  }
}

TEST_F(WhyTest, AFixChainShowsEveryMoveAndWhichRuleMovedItFirst) {
  touch(downloads() / "report.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  ASSERT_EQ(sandbox.run_with_answers({"fix", (pdfs() / "report.pdf").string()}, "~/Docs\n").exit_status, 0);

  const auto why = sandbox.run({"why", (docs() / "report.pdf").string()});

  EXPECT_EQ(why.exit_status, 0) << why.out << why.err;
  EXPECT_TRUE(contains(why.out, "~/Downloads/report.pdf -> ~/Sorted/PDFs/report.pdf")) << why.out;
  EXPECT_TRUE(contains(why.out, "Rule \"PDFs\"")) << why.out;
  EXPECT_TRUE(contains(why.out, "~/Sorted/PDFs/report.pdf -> ~/Docs/report.pdf")) << why.out;
  EXPECT_TRUE(contains(why.out, "Run 2")) << why.out;
  EXPECT_TRUE(contains(why.out, "fix")) << why.out;
  // The same story from its first name.
  const auto by_original = sandbox.run({"why", (downloads() / "report.pdf").string()});
  EXPECT_TRUE(contains(by_original.out, "~/Sorted/PDFs/report.pdf -> ~/Docs/report.pdf")) << by_original.out;
}

TEST_F(WhyTest, AFixWhoseOutcomeWasUnknownDoesNotSplitTheStoryOfALaterFix) {
  touch(downloads() / "report.pdf", "hello");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  // Run 2: a fix whose file was altered, then stopped before its rename, so recovery flags it as needing review.
  sandbox.alter_before_rename(1);
  sandbox.stop_before_rename(1);
  ASSERT_EQ(sandbox.run_with_answers({"fix", (pdfs() / "report.pdf").string()}, "~/Docs\n").exit_status, 128 + 9);
  sandbox.clear_faults();
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 1);
  ASSERT_EQ(rows("SELECT state FROM moves WHERE run_id = 2").at(0).at("state"), "needs_review");
  ASSERT_EQ(sandbox.run({"review", "resolve", "2"}).exit_status, 0);
  // Run 3 (or later): the fix is made again and works.
  const auto fix = sandbox.run_with_answers({"fix", (pdfs() / "report.pdf").string()}, "~/Docs\n");
  ASSERT_EQ(fix.exit_status, 0) << fix.out << fix.err;

  const auto why = sandbox.run({"why", (docs() / "report.pdf").string()});

  EXPECT_EQ(why.exit_status, 0) << why.out << why.err;
  // One story: the sort, then the fix that worked.
  EXPECT_TRUE(contains(why.out, "Rule \"PDFs\")\n  Run 3, ")) << why.out;
}

TEST_F(WhyTest, ADatabaseItCannotReadIsNotTakenForNoRecord) {
  fs::create_directories(sandbox.data_folder());
  std::ofstream(sandbox.database_path(), std::ios::binary) << "this is not a database, just text long enough";

  const auto why = sandbox.run({"why", "report.pdf"});

  EXPECT_EQ(why.exit_status, 1);
  EXPECT_FALSE(contains(why.err, "has no record")) << why.err;
  EXPECT_TRUE(contains(why.err, "cannot be read")) << why.err;
}

TEST_F(WhyTest, AnUndoneMoveSaysWhichRunPutItBackAndWhatAFreshPlanSays) {
  touch(downloads() / "report.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  ASSERT_EQ(sandbox.run({"undo"}).exit_status, 0);

  const auto why = sandbox.run({"why", (downloads() / "report.pdf").string()});

  EXPECT_EQ(why.exit_status, 0) << why.out << why.err;
  EXPECT_TRUE(contains(why.out, "put back by Run 2")) << why.out;
  // Back in Downloads, and put back counts as just added, so a fresh Plan waits for it to be idle again.
  EXPECT_TRUE(contains(why.out, "Now in Source folder ~/Downloads:\n  report.pdf: left alone, not idle yet"))
      << why.out;
}

TEST_F(WhyTest, ALearnedRuleMoveNamesTheLearnedRule) {
  touch(downloads() / "notes.xyz");
  ASSERT_EQ(sandbox.run_with_answers({"fix", (downloads() / "notes.xyz").string()}, "~/Docs\ny\n").exit_status, 0);
  touch(downloads() / "later.xyz");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);

  const auto why = sandbox.run({"why", "later.xyz"});

  EXPECT_EQ(why.exit_status, 0) << why.out << why.err;
  EXPECT_TRUE(contains(why.out, "Learned rule 1 (.xyz)")) << why.out;
  EXPECT_TRUE(contains(why.out, "Run 2")) << why.out;
}

// Files left alone.

TEST_F(WhyTest, AFileNotIdleYetSaysTheTimeLeft) {
  touch(downloads() / "fresh.pdf", "x", 20);  // 20 hours against the default 24

  const auto why = sandbox.run({"why", "fresh.pdf"});

  EXPECT_EQ(why.exit_status, 0) << why.out << why.err;
  EXPECT_TRUE(contains(why.out, "left alone, not idle yet (")) << why.out;
  EXPECT_TRUE(contains(why.out, "hours")) << why.out;
  EXPECT_TRUE(contains(why.out, " left")) << why.out;
  EXPECT_TRUE(contains(why.out, "Rule \"PDFs\"")) << why.out;
}

TEST_F(WhyTest, AnUnfinishedDownloadIsStillDownloading) {
  touch(downloads() / "movie.mp4.crdownload");

  const auto why = sandbox.run({"why", (downloads() / "movie.mp4.crdownload").string()});

  EXPECT_EQ(why.exit_status, 0) << why.out << why.err;
  EXPECT_TRUE(contains(why.out, "left alone, still downloading")) << why.out;
}

TEST_F(WhyTest, AnUnmatchedFileHasNoMatchingRule) {
  touch(downloads() / "notes.txt");

  const auto why = sandbox.run({"why", "notes.txt"});

  EXPECT_EQ(why.exit_status, 0) << why.out << why.err;
  EXPECT_TRUE(contains(why.out, "left alone, no matching rule")) << why.out;
}

TEST_F(WhyTest, AFileANeedsReviewMoveHoldsIsNeedsReview) {
  // The file was altered, then the program stopped before the rename, so recovery cannot tell: needs review.
  touch(downloads() / "a.pdf", "hello");
  sandbox.alter_before_rename(1);
  sandbox.stop_before_rename(1);
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 128 + 9);
  sandbox.clear_faults();
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 1);

  const auto why = sandbox.run({"why", (downloads() / "a.pdf").string()});

  EXPECT_EQ(why.exit_status, 0) << why.out << why.err;
  EXPECT_TRUE(contains(why.out, "left alone, needs review")) << why.out;
  EXPECT_TRUE(contains(why.out, "foldaway review resolve 1")) << why.out;
}

TEST_F(WhyTest, AFileLeftInTheBacklogIsInTheBacklog) {
  touch(downloads() / "old.pdf");
  ASSERT_EQ(sandbox.run_with_answers({"start"}, "n\n").exit_status, 0);  // leave the Backlog alone for good

  const auto why = sandbox.run({"why", "old.pdf"});

  EXPECT_EQ(why.exit_status, 0) << why.out << why.err;
  EXPECT_TRUE(contains(why.out, "old.pdf: left alone, in the Backlog")) << why.out;
}

TEST_F(WhyTest, AnUnknownFileSaysSoAndExits1) {
  const auto why = sandbox.run({"why", "nothing.pdf"});

  EXPECT_EQ(why.exit_status, 1);
  EXPECT_TRUE(contains(why.err, "nothing.pdf")) << why.err;
}

// A Learned rule whose destination can no longer be used (ticket 14 review): `run` leaves the file alone without a
// warning, an error or a non-zero exit, and `why` says which Learned rule it is, why it cannot be used, and how to turn
// it off.
TEST_F(WhyTest, ALearnedRuleWithAnUnusableDestinationIsSkippedQuietlyByRunAndExplainedByWhy) {
  touch(downloads() / "notes.xyz");
  ASSERT_EQ(sandbox.run_with_answers({"fix", (downloads() / "notes.xyz").string()}, "~/Docs\ny\n").exit_status, 0);
  fs::remove_all(docs());
  touch(docs(), "now a file");  // ~/Docs is no longer a folder
  touch(downloads() / "later.xyz");

  const auto run = sandbox.run({"run"});
  const auto status = sandbox.run({"status"});
  const auto why = sandbox.run({"why", "later.xyz"});

  EXPECT_EQ(run.exit_status, 0) << run.out << run.err;
  EXPECT_TRUE(fs::exists(downloads() / "later.xyz"));
  EXPECT_TRUE(contains(status.out, "Last error: none")) << status.out;
  EXPECT_EQ(why.exit_status, 0) << why.out << why.err;
  EXPECT_TRUE(contains(why.out, "left alone, destination is not a folder")) << why.out;
  EXPECT_TRUE(contains(why.out, "Learned rule 1 (.xyz -> ~/Docs)")) << why.out;
  EXPECT_TRUE(contains(why.out, "foldaway rules learned off 1")) << why.out;
}

// Read only.

TEST_F(WhyTest, ItMakesNoDatabaseAndWorksWhileTheLockIsHeld) {
  touch(downloads() / "notes.txt");
  const auto fresh = sandbox.run({"why", "notes.txt"});
  EXPECT_EQ(fresh.exit_status, 0) << fresh.err;
  EXPECT_FALSE(fs::exists(sandbox.data_folder()));

  touch(downloads() / "report.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  std::optional<foldaway::Lock> held = foldaway::Lock::try_take(sandbox.lock_path());
  ASSERT_TRUE(held);

  const auto why = sandbox.run({"why", "report.pdf"});

  EXPECT_EQ(why.exit_status, 0) << why.err;
  EXPECT_TRUE(contains(why.out, "Rule \"PDFs\"")) << why.out;
}

TEST_F(WhyTest, NamesAreEscaped) {
  touch(downloads() / "odd\rname.txt");

  const auto why = sandbox.run({"why", (downloads() / "odd\rname.txt").string()});

  EXPECT_EQ(why.exit_status, 0) << why.err;
  EXPECT_TRUE(contains(why.out, "odd\\rname.txt")) << why.out;
  EXPECT_FALSE(contains(why.out, "\r")) << why.out;
}
