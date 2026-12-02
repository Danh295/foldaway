// `foldaway start` and the Backlog (ticket 13), through the real program. Questions are answered through
// Sandbox::run_with_answers; Sandbox::run gives the program no terminal, so it must refuse to ask.
#include <gtest/gtest.h>

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

#include "db_reader.hpp"
#include "harness.hpp"

namespace {
namespace fs = std::filesystem;
using std::chrono::system_clock;

bool contains(const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; }

// Makes a file that arrived and last changed at the given time (30 days ago by default, so it is idle).
void touch(const fs::path& p, system_clock::time_point at = system_clock::now() - std::chrono::hours(24 * 30)) {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << "x";
  harness::set_file_dates(p, at, at);
}

std::string read(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

// idle_hours = 0, so a file that arrives after the cutoff can move at once.
const char* kPdfRules = R"(idle_hours = 0

[[rule]]
name = "PDFs"
destination = "~/Sorted/PDFs"
extensions = ["pdf"]
)";

std::vector<harness::Row> cutoff_rows(const harness::Sandbox& sandbox) {
  return harness::query(sandbox.database_path(), "SELECT at FROM backlog_cutoff");
}

system_clock::time_point cutoff_time(const harness::Sandbox& sandbox) {
  const auto rows = cutoff_rows(sandbox);
  if (rows.size() != 1) throw std::runtime_error("no Backlog cutoff saved");
  return system_clock::time_point(std::chrono::microseconds(std::stoll(rows[0].at("at"))));
}

// Saves a Backlog cutoff at the given time, as `start` answered No would, in a database brought up to date first.
void save_cutoff(const harness::Sandbox& sandbox, system_clock::time_point at) {
  // A Run makes the database at the current schema; the tests call this before making any file to move.
  if (sandbox.run({"run"}).exit_status != 0) throw std::runtime_error("the Run that makes the database failed");
  const auto us = std::chrono::duration_cast<std::chrono::microseconds>(at.time_since_epoch()).count();
  harness::execute(sandbox.database_path(),
                   "INSERT OR REPLACE INTO backlog_cutoff (id, at) VALUES (1, " + std::to_string(us) + ")");
}

class LockHeld {
 public:
  explicit LockHeld(const harness::Sandbox& sandbox) {
    fs::create_directories(sandbox.data_folder());
    fd_ = ::open(sandbox.lock_path().c_str(), O_RDWR | O_CREAT, 0644);
    if (fd_ < 0 || ::flock(fd_, LOCK_EX | LOCK_NB) != 0) throw std::runtime_error("cannot hold the lock");
  }
  ~LockHeld() { ::close(fd_); }
  LockHeld(const LockHeld&) = delete;
  LockHeld& operator=(const LockHeld&) = delete;

 private:
  int fd_ = -1;
};

}  // namespace

TEST(Start, WithoutATerminalPrintsACleanErrorAndMakesNothing) {
  harness::Sandbox sandbox;
  touch(sandbox.downloads() / "old.pdf");

  const auto result = sandbox.run({"start"});

  EXPECT_EQ(result.exit_status, 1);
  EXPECT_TRUE(contains(result.err, "needs a terminal")) << result.err;
  EXPECT_EQ(result.out, "");
  EXPECT_FALSE(fs::exists(sandbox.rules_path()));
  EXPECT_FALSE(fs::exists(sandbox.database_path()));
}

TEST(Start, CreatesTheDefaultRulesFileWhenThereIsNone) {
  harness::Sandbox sandbox;

  const auto result = sandbox.run_with_answers({"start"}, "y\n");

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(fs::exists(sandbox.rules_path()));
  EXPECT_TRUE(contains(result.out, "Created a default rules file at " + sandbox.rules_path().string())) << result.out;
}

TEST(Start, NeverReplacesAnExistingRulesFile) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);

  const auto result = sandbox.run_with_answers({"start"}, "y\n");

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_EQ(read(sandbox.rules_path()), kPdfRules);
  EXPECT_FALSE(contains(result.out, "Created")) << result.out;
}

TEST(Start, AnUnusableRulesFileStopsBeforeTheQuestion) {
  harness::Sandbox sandbox;
  sandbox.write_rules("[[rule]]\nname = \"x\"\n");  // no destination

  const auto result = sandbox.run_with_answers({"start"}, "n\n");

  EXPECT_EQ(result.exit_status, 1);
  EXPECT_FALSE(contains(result.out, "[y/N]")) << result.out;
  EXPECT_FALSE(fs::exists(sandbox.database_path()) && !cutoff_rows(sandbox).empty());
}

TEST(Start, ShowsADryRunSummaryAsksAboutTheBacklogAndEndsWithTheTimerCommand) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "old.pdf");
  touch(sandbox.downloads() / "notes.txt");

  const auto result = sandbox.run_with_answers({"start"}, "y\n");

  EXPECT_EQ(result.exit_status, 0) << result.err;
  // The summary: what would move where, and what is left alone, before the one question.
  EXPECT_TRUE(contains(result.out, "1 file -> ~/Sorted/PDFs (Rule \"PDFs\")")) << result.out;
  EXPECT_TRUE(contains(result.out, "1 item left alone: no matching rule")) << result.out;
  const auto question = result.out.find("Tidy the Backlog? [y/N]");
  ASSERT_NE(question, std::string::npos) << result.out;
  EXPECT_LT(result.out.find("1 file -> ~/Sorted/PDFs"), question);
  // Ends with the timer command, which it never runs itself, and the one-time permission prompt.
  const auto timer = result.out.find("brew services start foldaway");
  ASSERT_NE(timer, std::string::npos) << result.out;
  EXPECT_GT(timer, question);
  EXPECT_TRUE(contains(result.out, "macOS will ask once")) << result.out;
  EXPECT_TRUE(contains(result.out, "Downloads")) << result.out;
}

TEST(Start, YesSavesNoCutoffMovesNothingItselfAndTheNextRunTidiesTheBacklog) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "old.pdf");

  const auto result = sandbox.run_with_answers({"start"}, "y\n");

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "old.pdf"));  // start never moves a file
  if (fs::exists(sandbox.database_path())) EXPECT_TRUE(cutoff_rows(sandbox).empty());
  EXPECT_TRUE(contains(result.out, "The next Run tidies the Backlog")) << result.out;

  const auto run = sandbox.run({"run"});
  EXPECT_EQ(run.exit_status, 0) << run.err;
  EXPECT_TRUE(fs::exists(sandbox.root() / "Sorted" / "PDFs" / "old.pdf"));
}

TEST(Start, NoSavesACutoffSoTheBacklogIsNeverMovedButNewArrivalsAre) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "old.pdf");
  const auto before = system_clock::now();

  const auto result = sandbox.run_with_answers({"start"}, "n\n");

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "left alone for good")) << result.out;
  EXPECT_TRUE(contains(result.out, "foldaway run --backlog")) << result.out;
  const auto cutoff = cutoff_time(sandbox);
  EXPECT_GE(cutoff, before - std::chrono::seconds(1));
  EXPECT_LE(cutoff, system_clock::now());
  // A file that arrives after the cutoff is new, whatever the clock's finer steps.
  touch(sandbox.downloads() / "new.pdf", cutoff + std::chrono::minutes(1));

  const auto run = sandbox.run({"run"});

  EXPECT_EQ(run.exit_status, 0) << run.err;
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "old.pdf"));
  EXPECT_TRUE(contains(run.out, "old.pdf: left alone, in the Backlog")) << run.out;
  EXPECT_TRUE(fs::exists(sandbox.root() / "Sorted" / "PDFs" / "new.pdf"));
}

// The default idle time, 24 hours.
const char* kPdfRulesDefaultIdle = R"(
[[rule]]
name = "PDFs"
destination = "~/Sorted/PDFs"
extensions = ["pdf"]
)";

TEST(Start, NoLeavesAFileDownloadedMinutesBeforeOutOfTheBacklog) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRulesDefaultIdle);
  touch(sandbox.downloads() / "old.pdf");
  touch(sandbox.downloads() / "recent.pdf", system_clock::now() - std::chrono::minutes(5));

  const auto result = sandbox.run_with_answers({"start"}, "n\n");
  ASSERT_EQ(result.exit_status, 0) << result.err;
  const auto run = sandbox.run({"run"});

  EXPECT_EQ(run.exit_status, 0) << run.err;
  EXPECT_TRUE(contains(run.out, "old.pdf: left alone, in the Backlog")) << run.out;
  EXPECT_TRUE(contains(run.out, "recent.pdf: left alone, not idle yet")) << run.out;
}

TEST(Backlog, AFileNotYetIdleAtTheCutoffMovesOnceIdleWhileTheBacklogStays) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRulesDefaultIdle);
  // As if setup was answered No two days ago: recent.pdf had arrived an hour before (not idle then), old.pdf long
  // before (idle then).
  const auto cutoff = system_clock::now() - std::chrono::hours(48);
  save_cutoff(sandbox, cutoff);
  touch(sandbox.downloads() / "old.pdf", cutoff - std::chrono::hours(100));
  touch(sandbox.downloads() / "recent.pdf", cutoff - std::chrono::hours(1));

  const auto run = sandbox.run({"run"});

  EXPECT_EQ(run.exit_status, 0) << run.err;
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "old.pdf"));
  EXPECT_TRUE(contains(run.out, "old.pdf: left alone, in the Backlog")) << run.out;
  EXPECT_TRUE(fs::exists(sandbox.root() / "Sorted" / "PDFs" / "recent.pdf"));
}

TEST(Start, NoAnswerIsNo) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "old.pdf");

  const auto result = sandbox.run_with_answers({"start"}, "");  // end of input at once

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_EQ(cutoff_rows(sandbox).size(), 1u);
}

TEST(Start, AnsweringNoAgainKeepsTheFirstCutoff) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  const auto first = system_clock::now() - std::chrono::hours(24 * 10);
  save_cutoff(sandbox, first);

  const auto result = sandbox.run_with_answers({"start"}, "n\n");

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_EQ(std::chrono::floor<std::chrono::microseconds>(cutoff_time(sandbox)),
            std::chrono::floor<std::chrono::microseconds>(first));
}

TEST(Start, ASourceFolderItCannotReadIsReportedAndExitsOne) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  fs::permissions(sandbox.downloads(), fs::perms::none);

  const auto result = sandbox.run_with_answers({"start"}, "y\n");
  fs::permissions(sandbox.downloads(), fs::perms::owner_all);

  EXPECT_EQ(result.exit_status, 1);
  EXPECT_TRUE(contains(result.err, "Downloads")) << result.err;
  EXPECT_TRUE(contains(result.out, "brew services start foldaway")) << result.out;
}

TEST(Start, RefusesWhileAnotherCommandIsChangingFiles) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  LockHeld held(sandbox);

  const auto result = sandbox.run_with_answers({"start"}, "n\n");

  EXPECT_EQ(result.exit_status, 1);
  EXPECT_TRUE(contains(result.err, "Another foldaway command")) << result.err;
  EXPECT_FALSE(contains(result.out, "[y/N]")) << result.out;
}

TEST(Backlog, ADryRunShowsTheBacklogLeftAlone) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  save_cutoff(sandbox, system_clock::now() - std::chrono::hours(24));
  touch(sandbox.downloads() / "old.pdf");

  const auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "old.pdf: left alone, in the Backlog")) << result.out;
}

TEST(Backlog, RunBacklogYesClearsTheCutoffAndTidiesTheBacklogInThatRun) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  save_cutoff(sandbox, system_clock::now() - std::chrono::hours(24));
  touch(sandbox.downloads() / "old.pdf");

  const auto result = sandbox.run_with_answers({"run", "--backlog"}, "y\n");

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "Tidy the Backlog? [y/N]")) << result.out;
  EXPECT_TRUE(cutoff_rows(sandbox).empty());
  EXPECT_TRUE(fs::exists(sandbox.root() / "Sorted" / "PDFs" / "old.pdf"));
}

TEST(Backlog, RunBacklogNoKeepsTheCutoffAndStillTidiesNewArrivals) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  const auto cutoff = system_clock::now() - std::chrono::hours(24);
  save_cutoff(sandbox, cutoff);
  touch(sandbox.downloads() / "old.pdf");
  touch(sandbox.downloads() / "new.pdf", cutoff + std::chrono::hours(1));

  const auto result = sandbox.run_with_answers({"run", "--backlog"}, "n\n");

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_EQ(cutoff_rows(sandbox).size(), 1u);
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "old.pdf"));
  EXPECT_TRUE(fs::exists(sandbox.root() / "Sorted" / "PDFs" / "new.pdf"));
}

TEST(Backlog, RunBacklogWithoutATerminalPrintsACleanErrorAndChangesNothing) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  save_cutoff(sandbox, system_clock::now() - std::chrono::hours(24));
  touch(sandbox.downloads() / "old.pdf");

  const auto result = sandbox.run({"run", "--backlog"});

  EXPECT_EQ(result.exit_status, 1);
  EXPECT_TRUE(contains(result.err, "needs a terminal")) << result.err;
  EXPECT_EQ(cutoff_rows(sandbox).size(), 1u);
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "old.pdf"));
}

TEST(Backlog, RunBacklogWithNoCutoffSaysSoAndRuns) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "old.pdf");

  const auto result = sandbox.run_with_answers({"run", "--backlog"}, "");

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_FALSE(contains(result.out, "[y/N]")) << result.out;
  EXPECT_TRUE(contains(result.out, "No Backlog is being left alone")) << result.out;
  EXPECT_TRUE(fs::exists(sandbox.root() / "Sorted" / "PDFs" / "old.pdf"));
}

TEST(Backlog, APlainRunNeverAsks) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  save_cutoff(sandbox, system_clock::now() - std::chrono::hours(24));
  touch(sandbox.downloads() / "old.pdf");

  // Even given a terminal and a Yes, a plain run reads nothing and keeps the cutoff.
  const auto result = sandbox.run_with_answers({"run"}, "y\n");

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_FALSE(contains(result.out, "[y/N]")) << result.out;
  EXPECT_EQ(cutoff_rows(sandbox).size(), 1u);
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "old.pdf"));
}

TEST(Backlog, FixStillMovesABacklogFileBecauseAPersonChoseIt) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  save_cutoff(sandbox, system_clock::now() - std::chrono::hours(24));
  touch(sandbox.downloads() / "old.pdf");

  const auto fix = sandbox.run_with_answers({"fix", (sandbox.downloads() / "old.pdf").string()}, "~/Docs\n");

  EXPECT_EQ(fix.exit_status, 0) << fix.out << fix.err;
  EXPECT_TRUE(fs::exists(sandbox.root() / "Docs" / "old.pdf")) << fix.out;
  EXPECT_FALSE(fs::exists(sandbox.downloads() / "old.pdf"));
  EXPECT_EQ(cutoff_rows(sandbox).size(), 1u);  // fixing one file does not change the choice for the rest
}

TEST(Backlog, TheReceiptCountsTheBacklogLeftAlone) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  const auto cutoff = system_clock::now() - std::chrono::hours(24);
  save_cutoff(sandbox, cutoff);
  touch(sandbox.downloads() / "old.pdf");
  touch(sandbox.downloads() / "new.pdf", cutoff + std::chrono::hours(1));
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);

  const auto log = sandbox.run({"log"});

  EXPECT_EQ(log.exit_status, 0) << log.err;
  EXPECT_TRUE(contains(log.out, "in the Backlog: 1 (old.pdf)")) << log.out;
}

TEST(Backlog, StatusSaysTheBacklogIsLeftAloneAndHowToChangeIt) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  save_cutoff(sandbox, system_clock::now() - std::chrono::hours(24));

  const auto status = sandbox.run({"status"});

  EXPECT_EQ(status.exit_status, 0) << status.err;
  EXPECT_TRUE(contains(status.out, "Backlog: left alone for good since ")) << status.out;
  EXPECT_TRUE(contains(status.out, "\"foldaway run --backlog\"")) << status.out;
}

TEST(Backlog, StatusSaysNothingAboutTheBacklogWithoutACutoff) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);

  const auto status = sandbox.run({"status"});

  EXPECT_EQ(status.exit_status, 0) << status.err;
  EXPECT_FALSE(contains(status.out, "Backlog")) << status.out;
}

TEST(Backlog, BacklogCannotBeCombinedWithADryRunOrTheTimer) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);

  EXPECT_NE(sandbox.run_with_answers({"run", "--backlog", "--dry-run"}, "y\n").exit_status, 0);
  EXPECT_NE(sandbox.run_with_answers({"run", "--backlog", "--scheduled"}, "y\n").exit_status, 0);
  EXPECT_FALSE(fs::exists(sandbox.database_path()));
}
