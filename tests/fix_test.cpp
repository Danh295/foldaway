// `foldaway fix <file>` and Learned rules (ticket 14), through the real program. fix asks where one file should have
// gone, moves it there as its own Run of kind fix, and may add a Learned rule kept in the database. Answers reach the
// program through Sandbox::run_with_answers; plain run gives it no terminal.
#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "db_reader.hpp"
#include "harness.hpp"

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

std::string read(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

// The names inside a folder exactly as the disk keeps them (fs::exists ignores letter case on a Mac disk).
std::vector<std::string> names_in(const fs::path& folder) {
  std::vector<std::string> names;
  for (const auto& entry : fs::directory_iterator(folder)) names.push_back(entry.path().filename().string());
  return names;
}

const char* kPdfRules = R"(
[[rule]]
name = "PDFs"
destination = "~/Sorted/PDFs"
extensions = ["pdf"]
)";

struct FixTest : ::testing::Test {
  harness::Sandbox sandbox;
  fs::path downloads() const { return sandbox.downloads(); }
  fs::path pdfs() const { return sandbox.root() / "Sorted" / "PDFs"; }
  fs::path docs() const { return sandbox.root() / "Docs"; }
  std::vector<harness::Row> rows(const std::string& sql) const { return harness::query(sandbox.database_path(), sql); }
  void SetUp() override { sandbox.write_rules(kPdfRules); }
};

}  // namespace

TEST_F(FixTest, WithoutATerminalItPrintsACleanErrorAndRecordsNothing) {
  touch(downloads() / "notes.xyz");

  const auto fix = sandbox.run({"fix", (downloads() / "notes.xyz").string()});

  EXPECT_EQ(fix.exit_status, 1);
  EXPECT_TRUE(contains(fix.err, "needs a terminal")) << fix.err;
  EXPECT_EQ(fix.out, "");
  EXPECT_TRUE(fs::exists(downloads() / "notes.xyz"));
  EXPECT_FALSE(fs::exists(sandbox.database_path()));
}

TEST_F(FixTest, AFileFoldawayMovedGoesWhereTheUserSaysAsAFixRunWithAReceipt) {
  touch(downloads() / "a.pdf", "mine");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  ASSERT_TRUE(fs::exists(pdfs() / "a.pdf"));

  const auto fix = sandbox.run_with_answers({"fix", (pdfs() / "a.pdf").string()}, "~/Docs\n");

  EXPECT_EQ(fix.exit_status, 0) << fix.out << fix.err;
  EXPECT_EQ(read(docs() / "a.pdf"), "mine");
  EXPECT_FALSE(fs::exists(pdfs() / "a.pdf"));
  EXPECT_TRUE(contains(fix.out, "moved by Run 1")) << fix.out;
  EXPECT_TRUE(contains(fix.out, "~/Sorted/PDFs/a.pdf -> ~/Docs/a.pdf")) << fix.out;
  // A hand-written Rule covers .pdf, so a Learned rule could never fire: no question, and it says why.
  EXPECT_TRUE(contains(fix.out, "Your rules.toml sends .pdf to PDFs. Edit it to change that.")) << fix.out;
  EXPECT_FALSE(contains(fix.out, "From now on")) << fix.out;
  EXPECT_TRUE(contains(fix.out, "foldaway undo --run 2")) << fix.out;

  const auto runs = rows("SELECT * FROM runs ORDER BY id");
  ASSERT_EQ(runs.size(), 2u);
  EXPECT_EQ(runs[1].at("kind"), "fix");
  EXPECT_EQ(runs[1].at("state"), "finished");
  const auto moves = rows("SELECT * FROM moves WHERE run_id = 2");
  ASSERT_EQ(moves.size(), 1u);
  EXPECT_EQ(moves[0].at("state"), "done");
  // Two paths: where the file was before the fix (for recovery), and where undo puts it (where foldaway found it).
  EXPECT_EQ(moves[0].at("original_path"), (pdfs() / "a.pdf").string());
  EXPECT_EQ(moves[0].at("put_back_path"), (downloads() / "a.pdf").string());
  EXPECT_EQ(moves[0].at("destination_path"), (docs() / "a.pdf").string());
  EXPECT_TRUE(rows("SELECT * FROM learned_rules").empty());

  const auto log = sandbox.run({"log"});
  EXPECT_TRUE(contains(log.out, "Run 2, fix")) << log.out;
}

TEST_F(FixTest, AFileStillInASourceFolderIsMovedAndTheUserIsAskedAboutFromNowOn) {
  touch(downloads() / "notes.xyz", "notes");

  const auto fix = sandbox.run_with_answers({"fix", (downloads() / "notes.xyz").string()}, "~/Docs\nn\n");

  EXPECT_EQ(fix.exit_status, 0) << fix.out << fix.err;
  EXPECT_EQ(read(docs() / "notes.xyz"), "notes");
  EXPECT_TRUE(contains(fix.out, "From now on, move .xyz files to ~/Docs? [y/N]")) << fix.out;
  EXPECT_TRUE(rows("SELECT * FROM learned_rules").empty());
  const auto moves = rows("SELECT * FROM moves");
  ASSERT_EQ(moves.size(), 1u);
  EXPECT_EQ(moves[0].at("original_path"), (downloads() / "notes.xyz").string());
  EXPECT_EQ(rows("SELECT kind FROM runs").at(0).at("kind"), "fix");
}

TEST_F(FixTest, AFileSomeoneElseMovedIsRefusedAndNothingIsRecorded) {
  touch(downloads() / "a.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  touch(sandbox.root() / "Elsewhere" / "b.pdf", "theirs");
  // Also a file foldaway moved that someone then moved on by hand.
  fs::create_directories(sandbox.root() / "Mine");
  fs::rename(pdfs() / "a.pdf", sandbox.root() / "Mine" / "a.pdf");

  for (const fs::path& file : {sandbox.root() / "Elsewhere" / "b.pdf", sandbox.root() / "Mine" / "a.pdf"}) {
    const auto fix = sandbox.run_with_answers({"fix", file.string()}, "~/Docs\ny\n");
    EXPECT_EQ(fix.exit_status, 1) << file;
    EXPECT_TRUE(contains(fix.err, "foldaway did not move")) << fix.err;
    EXPECT_TRUE(fs::exists(file));
  }
  EXPECT_FALSE(fs::exists(docs()));
  EXPECT_EQ(rows("SELECT * FROM runs").size(), 1u);
  EXPECT_EQ(rows("SELECT * FROM moves").size(), 1u);
  EXPECT_TRUE(rows("SELECT * FROM learned_rules").empty());
}

TEST_F(FixTest, ARefusalWithNoDatabaseYetMakesNothingOnDisk) {
  touch(sandbox.root() / "Elsewhere" / "b.pdf");

  const auto fix = sandbox.run_with_answers({"fix", (sandbox.root() / "Elsewhere" / "b.pdf").string()}, "~/Docs\n");

  EXPECT_EQ(fix.exit_status, 1);
  EXPECT_TRUE(contains(fix.err, "foldaway did not move")) << fix.err;
  EXPECT_FALSE(fs::exists(sandbox.data_folder()));
}

TEST_F(FixTest, StatusShowsAFixRunAsTheLastRun) {
  touch(downloads() / "notes.xyz");
  ASSERT_EQ(sandbox.run_with_answers({"fix", (downloads() / "notes.xyz").string()}, "~/Docs\nn\n").exit_status, 0);

  const auto status = sandbox.run({"status"});

  EXPECT_TRUE(contains(status.out, "Last Run: Run 1, fix, ")) << status.out;
  EXPECT_TRUE(contains(status.out, "moved 1 file")) << status.out;
}

TEST_F(FixTest, AHardLinkToAFileFoldawayMovedIsNotTakenForThatMove) {
  touch(downloads() / "a.pdf", "mine");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  fs::create_hard_link(pdfs() / "a.pdf", downloads() / "link.pdf");

  const auto fix = sandbox.run_with_answers({"fix", (downloads() / "link.pdf").string()}, "~/Docs\n");

  EXPECT_EQ(fix.exit_status, 0) << fix.out << fix.err;
  EXPECT_TRUE(contains(fix.out, "is in the Source folder")) << fix.out;
  EXPECT_FALSE(contains(fix.out, "moved by Run")) << fix.out;
  EXPECT_EQ(rows("SELECT fixes_move_id FROM moves WHERE run_id = 2").at(0).at("fixes_move_id"), "");
}

TEST_F(FixTest, AFileWithNoExtensionIsMovedWithNoQuestion) {
  touch(downloads() / "README", "read me");

  const auto fix = sandbox.run_with_answers({"fix", (downloads() / "README").string()}, "~/Docs\n");

  EXPECT_EQ(fix.exit_status, 0) << fix.out << fix.err;
  EXPECT_EQ(read(docs() / "README"), "read me");
  EXPECT_FALSE(contains(fix.out, "From now on")) << fix.out;
  EXPECT_FALSE(contains(fix.out, "rules.toml")) << fix.out;
}

TEST_F(FixTest, AnEmptyAnswerOrTheEndOfInputMovesNothingAndRecordsNothing) {
  touch(downloads() / "notes.xyz");

  for (const std::string answers : {"\n", ""}) {
    const auto fix = sandbox.run_with_answers({"fix", (downloads() / "notes.xyz").string()}, answers);
    EXPECT_EQ(fix.exit_status, 1);
    EXPECT_TRUE(contains(fix.out, "Nothing was moved")) << fix.out;
  }
  EXPECT_TRUE(fs::exists(downloads() / "notes.xyz"));
  EXPECT_FALSE(fs::exists(sandbox.database_path()) && !rows("SELECT * FROM runs").empty());
}

TEST_F(FixTest, AFolderNothingMayGoIntoIsRefusedBeforeAnythingIsRecorded) {
  touch(downloads() / "notes.xyz");

  const auto into_data = sandbox.run_with_answers({"fix", (downloads() / "notes.xyz").string()},
                                                  "~/Library/Application Support/Foldaway\n");
  EXPECT_EQ(into_data.exit_status, 1);
  const auto relative = sandbox.run_with_answers({"fix", (downloads() / "notes.xyz").string()}, "Docs\n");
  EXPECT_EQ(relative.exit_status, 1);
  EXPECT_TRUE(contains(relative.err, "~/")) << relative.err;
  const auto same_folder = sandbox.run_with_answers({"fix", (downloads() / "notes.xyz").string()}, "~/Downloads\n");
  EXPECT_EQ(same_folder.exit_status, 1);

  EXPECT_TRUE(fs::exists(downloads() / "notes.xyz"));
  EXPECT_FALSE(fs::exists(sandbox.database_path()) && !rows("SELECT * FROM runs").empty());
}

TEST_F(FixTest, UndoOfAFixRunPutsTheFileWhereFoldawayFirstFoundIt) {
  touch(downloads() / "a.pdf", "mine");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  ASSERT_EQ(sandbox.run_with_answers({"fix", (pdfs() / "a.pdf").string()}, "~/Docs\n").exit_status, 0);

  const auto undo = sandbox.run({"undo"});

  EXPECT_EQ(undo.exit_status, 0) << undo.out << undo.err;
  EXPECT_TRUE(contains(undo.out, "Put back 1 file from Run 2")) << undo.out;
  EXPECT_EQ(read(downloads() / "a.pdf"), "mine");
  EXPECT_FALSE(fs::exists(pdfs() / "a.pdf"));
  EXPECT_FALSE(fs::exists(docs() / "a.pdf"));
}

TEST_F(FixTest, FixingAFixKeepsWhereFoldawayFirstFoundTheFile) {
  touch(downloads() / "a.pdf", "mine");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  ASSERT_EQ(sandbox.run_with_answers({"fix", (pdfs() / "a.pdf").string()}, "~/Docs\n").exit_status, 0);

  const auto again = sandbox.run_with_answers({"fix", (docs() / "a.pdf").string()}, "~/Taxes\n");

  ASSERT_EQ(again.exit_status, 0) << again.out << again.err;
  EXPECT_TRUE(contains(again.out, "moved by Run 2")) << again.out;
  EXPECT_EQ(rows("SELECT put_back_path FROM moves WHERE run_id = 3").at(0).at("put_back_path"),
            (downloads() / "a.pdf").string());
  ASSERT_EQ(sandbox.run({"undo"}).exit_status, 0);
  EXPECT_EQ(read(downloads() / "a.pdf"), "mine");
}

TEST_F(FixTest, UndoOfAFixAlsoSettlesTheMoveItReplacedSoTheNextUndoReachesTheOlderRun) {
  touch(downloads() / "old.pdf", "old");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);  // Run 1
  touch(downloads() / "new.pdf", "new");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);  // Run 2
  ASSERT_EQ(sandbox.run_with_answers({"fix", (pdfs() / "new.pdf").string()}, "~/Docs\n").exit_status, 0);  // Run 3
  ASSERT_EQ(sandbox.run({"undo"}).exit_status, 0);  // Run 4 undoes Run 3
  ASSERT_EQ(read(downloads() / "new.pdf"), "new");

  const auto log = sandbox.run({"log"});
  EXPECT_TRUE(contains(log.out, "new.pdf (put back by Run 4)")) << log.out;
  const auto again = sandbox.run({"undo"});

  EXPECT_EQ(again.exit_status, 0) << again.out << again.err;
  EXPECT_TRUE(contains(again.out, "from Run 1")) << again.out;
  EXPECT_EQ(read(downloads() / "old.pdf"), "old");
  EXPECT_EQ(rows("SELECT state FROM moves WHERE run_id = 2").at(0).at("state"), "undone");
  const auto run_two = sandbox.run({"undo", "--run", "2"});
  EXPECT_TRUE(contains(run_two.out, "already put back")) << run_two.out;
}

TEST_F(FixTest, UndoOfAFixedFixSettlesEveryMoveItReplaced) {
  touch(downloads() / "a.pdf", "mine");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  ASSERT_EQ(sandbox.run_with_answers({"fix", (pdfs() / "a.pdf").string()}, "~/Docs\n").exit_status, 0);
  ASSERT_EQ(sandbox.run_with_answers({"fix", (docs() / "a.pdf").string()}, "~/Taxes\n").exit_status, 0);

  ASSERT_EQ(sandbox.run({"undo"}).exit_status, 0);

  EXPECT_EQ(read(downloads() / "a.pdf"), "mine");
  for (const auto& m : rows("SELECT state FROM moves WHERE run_id IN (1, 2)")) EXPECT_EQ(m.at("state"), "undone");
  const auto again = sandbox.run({"undo"});
  EXPECT_TRUE(contains(again.out, "Nothing to undo")) << again.out << again.err;
}

TEST_F(FixTest, AnUndoOfAFixStoppedAfterItsRenameSettlesTheReplacedMoveOnRecovery) {
  touch(downloads() / "a.pdf", "mine");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  ASSERT_EQ(sandbox.run_with_answers({"fix", (pdfs() / "a.pdf").string()}, "~/Docs\n").exit_status, 0);
  sandbox.stop_after_rename(1);
  ASSERT_EQ(sandbox.run({"undo"}).exit_status, 128 + 9);
  sandbox.clear_faults();

  const auto again = sandbox.run({"undo"});

  EXPECT_TRUE(contains(again.out, "found moved")) << again.out;
  EXPECT_TRUE(contains(again.out, "Nothing to undo")) << again.out << again.err;
  EXPECT_EQ(read(downloads() / "a.pdf"), "mine");
  EXPECT_EQ(rows("SELECT state FROM moves WHERE run_id = 1").at(0).at("state"), "undone");
}

TEST_F(FixTest, AFixRunStoppedAfterItsMoveIsSettledByThePathBeforeTheFixAndUndoneToTheFirstPath) {
  touch(downloads() / "a.pdf", "mine");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  sandbox.stop_after_rename(1);
  const auto stopped = sandbox.run_with_answers({"fix", (pdfs() / "a.pdf").string()}, "~/Docs\n");
  ASSERT_EQ(stopped.exit_status, 128 + 9) << stopped.out << stopped.err;
  ASSERT_TRUE(fs::exists(docs() / "a.pdf"));
  sandbox.clear_faults();

  const auto undo = sandbox.run({"undo"});

  EXPECT_EQ(undo.exit_status, 0) << undo.out << undo.err;
  EXPECT_TRUE(contains(undo.out, "found moved to ~/Docs/a.pdf")) << undo.out;
  EXPECT_EQ(read(downloads() / "a.pdf"), "mine");
  EXPECT_FALSE(fs::exists(docs() / "a.pdf"));
}

TEST_F(FixTest, AFixRunStoppedBeforeItsMoveIsSettledAsNotMoved) {
  touch(downloads() / "a.pdf", "mine");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  sandbox.stop_before_rename(1);
  ASSERT_EQ(sandbox.run_with_answers({"fix", (pdfs() / "a.pdf").string()}, "~/Docs\n").exit_status, 128 + 9);
  sandbox.clear_faults();

  const auto run = sandbox.run({"run"});

  EXPECT_TRUE(contains(run.out, "found not moved, still at ~/Sorted/PDFs/a.pdf")) << run.out;
  EXPECT_EQ(read(pdfs() / "a.pdf"), "mine");
}

TEST_F(FixTest, ARuleThatListsTheExtensionButAlsoNeedsANameDoesNotCoverIt) {
  sandbox.write_rules(R"(
[[rule]]
name = "Invoices"
destination = "~/Invoices"
extensions = ["pdf"]
name_glob = "invoice*"
)");
  touch(downloads() / "report.pdf");

  const auto fix = sandbox.run_with_answers({"fix", (downloads() / "report.pdf").string()}, "~/Docs\nn\n");

  EXPECT_EQ(fix.exit_status, 0) << fix.out << fix.err;
  EXPECT_TRUE(contains(fix.out, "From now on, move .pdf files to ~/Docs?")) << fix.out;
  EXPECT_FALSE(contains(fix.out, "rules.toml sends")) << fix.out;
}

TEST_F(FixTest, AFileAMoveNeedingReviewHoldsIsRefused) {
  touch(downloads() / "a.pdf", "mine");
  sandbox.alter_before_rename(1);
  sandbox.stop_before_rename(1);
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 128 + 9);
  sandbox.clear_faults();

  const auto fix = sandbox.run_with_answers({"fix", (downloads() / "a.pdf").string()}, "~/Docs\n");

  EXPECT_EQ(fix.exit_status, 1) << fix.out << fix.err;
  EXPECT_TRUE(contains(fix.err, "needs review")) << fix.err;
  EXPECT_TRUE(fs::exists(downloads() / "a.pdf"));
  EXPECT_FALSE(fs::exists(docs()));
  EXPECT_TRUE(rows("SELECT * FROM runs WHERE kind = 'fix'").empty());
}

// Learned rules.

TEST_F(FixTest, YesAddsALearnedRuleThatMovesLaterFilesWithTheTopLevelIdleTime) {
  sandbox.write_rules(std::string("idle_hours = 48\n") + kPdfRules);
  touch(downloads() / "notes.xyz", "first");

  const auto fix = sandbox.run_with_answers({"fix", (downloads() / "notes.xyz").string()}, "~/Docs\ny\n");

  ASSERT_EQ(fix.exit_status, 0) << fix.out << fix.err;
  EXPECT_TRUE(contains(fix.out, "Added Learned rule 1")) << fix.out;
  EXPECT_FALSE(contains(read(sandbox.rules_path()), "xyz")) << "never written to the rules file";
  const auto learned = rows("SELECT * FROM learned_rules");
  ASSERT_EQ(learned.size(), 1u);
  EXPECT_EQ(learned[0].at("extension"), "xyz");
  EXPECT_EQ(learned[0].at("destination"), docs().string());
  EXPECT_EQ(learned[0].at("enabled"), "1");
  EXPECT_EQ(learned[0].at("created_by_run"), "1");

  touch(downloads() / "old.XYZ", "old");
  touch(downloads() / "young.xyz", "young", 30);  // idle for a Rule's 24 hours, not the top-level 48
  const auto run = sandbox.run({"run"});

  EXPECT_EQ(run.exit_status, 0) << run.out << run.err;
  EXPECT_EQ(read(docs() / "old.XYZ"), "old");
  EXPECT_TRUE(fs::exists(downloads() / "young.xyz")) << run.out;
  EXPECT_TRUE(contains(run.out, "Learned rule 1")) << run.out;
  const auto dry = sandbox.run({"run", "--dry-run"});
  EXPECT_TRUE(contains(dry.out, "young.xyz: left alone, not idle yet")) << dry.out;
}

// Ticket 40: what fix prints when it adds a Learned rule, and the Receipt line after it, is short lines that fit an
// 80-column terminal for typical paths, and still says the rule, where files go, that rules-file Rules win, how to
// list Learned rules, and how to see and undo the Run.
TEST_F(FixTest, TheLinesAboutANewLearnedRuleFitAnEightyColumnTerminal) {
  touch(downloads() / "todo.txt", "first");
  touch(downloads() / "list.txt", "second");

  const auto fix = sandbox.run_with_answers({"fix", (downloads() / "todo.txt").string()}, "~/Documents/Notes\ny\n");
  ASSERT_EQ(fix.exit_status, 0) << fix.out << fix.err;
  EXPECT_TRUE(contains(fix.out, "Added Learned rule 1 (.txt -> ~/Documents/Notes).\n"
                                "From now on, idle .txt files go there; Rules in your rules file still win.\n"
                                "\"foldaway rules learned\" lists Learned rules.\n"
                                "Receipt saved: \"foldaway log\" shows it.\n"
                                "\"foldaway undo --run 1\" puts it back where foldaway first found it.\n"))
      << fix.out;

  const auto again = sandbox.run_with_answers({"fix", (downloads() / "list.txt").string()}, "~/Documents/Lists\ny\n");
  ASSERT_EQ(again.exit_status, 0) << again.out << again.err;
  EXPECT_TRUE(contains(again.out, "Turned off Learned rule 1 (.txt -> ~/Documents/Notes).\n"
                                  "Only one Learned rule is on for each extension.\n"))
      << again.out;

  for (const auto* result : {&fix, &again}) {
    std::istringstream lines(result->out);
    for (std::string line; std::getline(lines, line);) {
      // Piped answers are not echoed, so the questions and the Moved line share one line here.
      if (line.starts_with("Where should it go?")) continue;
      EXPECT_LE(line.size(), 80u) << line;
    }
  }
}

TEST_F(FixTest, ALearnedRuleLosesToAHandWrittenRule) {
  touch(downloads() / "notes.xyz");
  ASSERT_EQ(sandbox.run_with_answers({"fix", (downloads() / "notes.xyz").string()}, "~/Docs\ny\n").exit_status, 0);
  sandbox.write_rules(std::string(kPdfRules) + R"(
[[rule]]
name = "Notes"
destination = "~/Notes"
extensions = ["xyz"]
)");
  touch(downloads() / "later.xyz");

  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);

  EXPECT_TRUE(fs::exists(sandbox.root() / "Notes" / "later.xyz"));
}

TEST_F(FixTest, RulesLearnedListsThemAndOffAndOnSwitchOne) {
  const auto none = sandbox.run({"rules", "learned"});
  EXPECT_EQ(none.exit_status, 0) << none.err;
  EXPECT_TRUE(contains(none.out, "No Learned rules yet")) << none.out;
  EXPECT_FALSE(fs::exists(sandbox.database_path()));

  touch(downloads() / "notes.xyz");
  ASSERT_EQ(sandbox.run_with_answers({"fix", (downloads() / "notes.xyz").string()}, "~/Docs\ny\n").exit_status, 0);
  const auto list = sandbox.run({"rules", "learned"});
  EXPECT_EQ(list.exit_status, 0) << list.err;
  EXPECT_TRUE(contains(list.out, "1  on   .xyz -> ~/Docs")) << list.out;

  const auto off = sandbox.run({"rules", "learned", "off", "1"});
  EXPECT_EQ(off.exit_status, 0) << off.err;
  EXPECT_TRUE(contains(sandbox.run({"rules", "learned"}).out, "1  off  .xyz -> ~/Docs"));
  touch(downloads() / "later.xyz");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  EXPECT_TRUE(fs::exists(downloads() / "later.xyz")) << "a Learned rule that is off moves nothing";
  EXPECT_TRUE(contains(sandbox.run({"unsorted"}).out, "later.xyz"));

  const auto on = sandbox.run({"rules", "learned", "on", "1"});
  EXPECT_EQ(on.exit_status, 0) << on.err;
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  EXPECT_TRUE(fs::exists(docs() / "later.xyz"));

  const auto missing = sandbox.run({"rules", "learned", "off", "7"});
  EXPECT_EQ(missing.exit_status, 1);
  EXPECT_TRUE(contains(missing.err, "There is no Learned rule 7")) << missing.err;
}

TEST_F(FixTest, ALearnedRuleStaysAfterUndoOfItsFixRunAndUndoSaysHowToTurnItOff) {
  touch(downloads() / "notes.xyz", "notes");
  ASSERT_EQ(sandbox.run_with_answers({"fix", (downloads() / "notes.xyz").string()}, "~/Docs\ny\n").exit_status, 0);

  const auto undo = sandbox.run({"undo"});

  EXPECT_EQ(undo.exit_status, 0) << undo.out << undo.err;
  EXPECT_EQ(read(downloads() / "notes.xyz"), "notes");
  EXPECT_TRUE(contains(undo.out, "Learned rule 1 (.xyz -> ~/Docs) stays")) << undo.out;
  EXPECT_TRUE(contains(undo.out, "\"foldaway rules learned off 1\"")) << undo.out;
  EXPECT_EQ(rows("SELECT enabled FROM learned_rules").at(0).at("enabled"), "1");
}

TEST_F(FixTest, ANewLearnedRuleForAnExtensionTurnsOffTheOlderOne) {
  touch(downloads() / "a.xyz");
  ASSERT_EQ(sandbox.run_with_answers({"fix", (downloads() / "a.xyz").string()}, "~/Docs\ny\n").exit_status, 0);
  touch(downloads() / "b.xyz");

  const auto fix = sandbox.run_with_answers({"fix", (downloads() / "b.xyz").string()}, "~/Notes\ny\n");

  ASSERT_EQ(fix.exit_status, 0) << fix.out << fix.err;
  const auto learned = rows("SELECT id, enabled FROM learned_rules ORDER BY id");
  ASSERT_EQ(learned.size(), 2u);
  EXPECT_EQ(learned[0].at("enabled"), "0");
  EXPECT_EQ(learned[1].at("enabled"), "1");
  EXPECT_TRUE(contains(fix.out, "Learned rule 1")) << "says it turned the older one off: " << fix.out;
}


TEST_F(FixTest, TheMovedFileKeepsItsNameAsOnDiskNotTheLetterCaseTheUserTyped) {
  touch(downloads() / "Report.xyz", "mine");
  if (!fs::exists(downloads() / "REPORT.XYZ")) GTEST_SKIP() << "this disk tells letter case apart";

  const auto fix = sandbox.run_with_answers({"fix", (downloads() / "REPORT.XYZ").string()}, "~/Docs\nn\n");

  EXPECT_EQ(fix.exit_status, 0) << fix.out << fix.err;
  EXPECT_EQ(names_in(docs()), std::vector<std::string>{"Report.xyz"});
  EXPECT_TRUE(contains(fix.out, "Report.xyz is in the Source folder")) << fix.out;
  EXPECT_TRUE(contains(fix.out, "Moved ~/Downloads/Report.xyz -> ~/Docs/Report.xyz")) << fix.out;
  EXPECT_FALSE(contains(fix.out, "REPORT")) << fix.out;
  const auto moves = rows("SELECT * FROM moves");
  ASSERT_EQ(moves.size(), 1u);
  EXPECT_EQ(moves[0].at("original_path"), (downloads() / "Report.xyz").string());
  EXPECT_EQ(moves[0].at("destination_path"), (docs() / "Report.xyz").string());
}

TEST_F(FixTest, AFileFoldawayMovedTypedInOtherLetterCaseKeepsItsNameAsOnDisk) {
  touch(downloads() / "Report.pdf", "mine");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  if (!fs::exists(pdfs() / "report.PDF")) GTEST_SKIP() << "this disk tells letter case apart";

  const auto fix = sandbox.run_with_answers({"fix", (pdfs() / "report.PDF").string()}, "~/Docs\n");

  EXPECT_EQ(fix.exit_status, 0) << fix.out << fix.err;
  EXPECT_EQ(names_in(docs()), std::vector<std::string>{"Report.pdf"});
  EXPECT_TRUE(contains(fix.out, "Report.pdf was moved by Run 1")) << fix.out;
  EXPECT_TRUE(contains(fix.out, "Moved ~/Sorted/PDFs/Report.pdf -> ~/Docs/Report.pdf")) << fix.out;
  const auto moves = rows("SELECT * FROM moves WHERE run_id = 2");
  ASSERT_EQ(moves.size(), 1u);
  EXPECT_EQ(moves[0].at("original_path"), (pdfs() / "Report.pdf").string());
  EXPECT_EQ(moves[0].at("destination_path"), (docs() / "Report.pdf").string());
}

TEST_F(FixTest, TwoFixesAtOnceAddOnlyOneLearnedRuleForTheSameExtensionAndFolder) {
  touch(downloads() / "a.xyz", "a");
  touch(downloads() / "b.xyz", "b");

  // The first fix waits at its "from now on" question (it holds no Lock while the user answers) ...
  harness::Running first = sandbox.start_answering({"fix", (downloads() / "a.xyz").string()});
  first.wait_for_output("Where should it go?");
  first.answer("~/Docs");
  first.wait_for_output("From now on, move .xyz files to ~/Docs?");
  // ... while a second fix adds the same Learned rule.
  const auto second = sandbox.run_with_answers({"fix", (downloads() / "b.xyz").string()}, "~/Docs\ny\n");
  ASSERT_EQ(second.exit_status, 0) << second.out << second.err;
  ASSERT_TRUE(contains(second.out, "Added Learned rule 1 (.xyz -> ~/Docs)")) << second.out;
  first.answer("y");
  const auto result = first.finish();

  EXPECT_EQ(result.exit_status, 0) << result.out << result.err;
  EXPECT_EQ(read(docs() / "a.xyz"), "a");
  EXPECT_EQ(read(docs() / "b.xyz"), "b");
  EXPECT_TRUE(contains(result.out, "Learned rule 1 (.xyz -> ~/Docs) already sends .xyz files there.")) << result.out;
  EXPECT_FALSE(contains(result.out, "Added")) << result.out;
  EXPECT_FALSE(contains(result.out, "Turned off")) << result.out;
  const auto learned = rows("SELECT * FROM learned_rules");
  ASSERT_EQ(learned.size(), 1u);
  EXPECT_EQ(learned[0].at("enabled"), "1");
}

TEST_F(FixTest, ALearnedRuleNameHoldingAControlCharacterIsEscapedOnceEverywhereItIsPrinted) {
  // The extension is part of a Learned rule's name, and the disk controls it: here it holds a tab.
  const std::string extension = "x\ty";
  touch(downloads() / ("a." + extension));
  touch(downloads() / ("c." + extension));
  const auto raw_tab = [](const harness::Result& r) { return contains(r.out + r.err, "\t"); };
  const auto twice = [](const harness::Result& r) { return contains(r.out + r.err, "\\\\t"); };
  std::vector<std::pair<std::string, harness::Result>> outputs;

  outputs.emplace_back("fix", sandbox.run_with_answers({"fix", (downloads() / ("a." + extension)).string()},
                                                       "~/Docs\ny\n"));
  EXPECT_TRUE(contains(outputs.back().second.out, "Added Learned rule 1 (.x\\ty -> ~/Docs)"))
      << outputs.back().second.out;
  outputs.emplace_back("fix again", sandbox.run_with_answers({"fix", (downloads() / ("c." + extension)).string()},
                                                             "~/Other\ny\n"));
  EXPECT_TRUE(contains(outputs.back().second.out, "Turned off Learned rule 1 (.x\\ty -> ~/Docs)"))
      << outputs.back().second.out;
  outputs.emplace_back("rules learned on", sandbox.run({"rules", "learned", "on", "1"}));
  EXPECT_TRUE(contains(outputs.back().second.out, "Learned rule 1 (.x\\ty -> ~/Docs) is now on"))
      << outputs.back().second.out;
  outputs.emplace_back("rules learned", sandbox.run({"rules", "learned"}));
  EXPECT_TRUE(contains(outputs.back().second.out, ".x\\ty -> ~/Docs")) << outputs.back().second.out;

  touch(downloads() / ("b." + extension));
  outputs.emplace_back("dry run", sandbox.run({"run", "--dry-run"}));
  EXPECT_TRUE(contains(outputs.back().second.out, "(Rule \"Learned rule 1 (.x\\ty)\")")) << outputs.back().second.out;
  outputs.emplace_back("run", sandbox.run({"run"}));
  EXPECT_TRUE(contains(outputs.back().second.out, "(Rule \"Learned rule 1 (.x\\ty)\")")) << outputs.back().second.out;
  outputs.emplace_back("log", sandbox.run({"log"}));
  EXPECT_TRUE(contains(outputs.back().second.out, "Rule \"Learned rule 1 (.x\\ty)\", 1 file"))
      << outputs.back().second.out;
  outputs.emplace_back("why", sandbox.run({"why", (docs() / ("b." + extension)).string()}));
  EXPECT_TRUE(contains(outputs.back().second.out, "(Rule \"Learned rule 1 (.x\\ty)\")")) << outputs.back().second.out;
  outputs.emplace_back("fix of a Learned rule's move",
                       sandbox.run_with_answers({"fix", (docs() / ("b." + extension)).string()}, ""));
  EXPECT_TRUE(contains(outputs.back().second.out, "(Rule \"Learned rule 1 (.x\\ty)\")")) << outputs.back().second.out;

  // A Learned rule whose folder cannot be used is explained by why.
  fs::rename(docs(), sandbox.root() / "Docs moved");
  std::ofstream(docs()) << "a file, not a folder";
  touch(downloads() / ("d." + extension));
  outputs.emplace_back("why, folder unusable", sandbox.run({"why", (downloads() / ("d." + extension)).string()}));
  EXPECT_TRUE(contains(outputs.back().second.out, "Learned rule 1 (.x\\ty -> ~/Docs) cannot use its folder"))
      << outputs.back().second.out;

  for (const auto& [command, result] : outputs) {
    EXPECT_FALSE(raw_tab(result)) << command << ": " << result.out << result.err;
    EXPECT_FALSE(twice(result)) << command << ": " << result.out << result.err;
  }
  // Undo of the fix Run that added it says it stays.
  const auto undo = sandbox.run({"undo", "--run", "1"});
  EXPECT_TRUE(contains(undo.out, "Learned rule 1 (.x\\ty -> ~/Docs) stays")) << undo.out << undo.err;
  EXPECT_FALSE(raw_tab(undo)) << undo.out << undo.err;
  EXPECT_FALSE(twice(undo)) << undo.out << undo.err;
}

// Ticket 41: a bare name is looked up as `why` looks it up. The program runs with HOME as its working folder, so a
// name found nowhere there comes from the Source folders or the Record.
TEST_F(FixTest, ABareNameIsFoundInASourceFolder) {
  touch(downloads() / "todo.txt", "todo");

  const auto fix = sandbox.run_with_answers({"fix", "todo.txt"}, "~/Docs\nn\n");

  EXPECT_EQ(fix.exit_status, 0) << fix.out << fix.err;
  EXPECT_EQ(read(docs() / "todo.txt"), "todo");
  EXPECT_TRUE(contains(fix.out, "Moved ~/Downloads/todo.txt -> ~/Docs/todo.txt")) << fix.out;
}

TEST_F(FixTest, ABareNameIsFoundByTheRecordAfterFoldawayMovedIt) {
  touch(downloads() / "a.pdf", "mine");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  ASSERT_TRUE(fs::exists(pdfs() / "a.pdf"));

  const auto fix = sandbox.run_with_answers({"fix", "a.pdf"}, "~/Docs\n");

  EXPECT_EQ(fix.exit_status, 0) << fix.out << fix.err;
  EXPECT_EQ(read(docs() / "a.pdf"), "mine");
  EXPECT_TRUE(contains(fix.out, "a.pdf was moved by Run 1")) << fix.out;
  EXPECT_TRUE(contains(fix.out, "Moved ~/Sorted/PDFs/a.pdf -> ~/Docs/a.pdf")) << fix.out;
}

TEST_F(FixTest, ABareNameFoundNowhereMovesAndRecordsNothing) {
  touch(downloads() / "other.txt");

  const auto fix = sandbox.run_with_answers({"fix", "todo.txt"}, "~/Docs\n");

  EXPECT_EQ(fix.exit_status, 1);
  EXPECT_TRUE(contains(fix.err, "There is no file named todo.txt here, in a Source folder or where foldaway moved"))
      << fix.err;
  EXPECT_FALSE(contains(fix.out, "Where should it go")) << fix.out;
  EXPECT_FALSE(fs::exists(sandbox.database_path()));
}

TEST_F(FixTest, ABareNameThatMatchesSeveralFilesListsThemAndChangesNothing) {
  touch(downloads() / "a.pdf", "moved");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  touch(downloads() / "a.pdf", "new");

  const auto fix = sandbox.run_with_answers({"fix", "a.pdf"}, "~/Docs\n");

  EXPECT_EQ(fix.exit_status, 1);
  EXPECT_TRUE(contains(fix.err, "More than one file is or was named a.pdf:\n"
                                "  ~/Downloads/a.pdf\n  ~/Sorted/PDFs/a.pdf\n"))
      << fix.err;
  EXPECT_TRUE(contains(fix.err, "with the full path")) << fix.err;
  EXPECT_FALSE(contains(fix.out, "Where should it go")) << fix.out;
  EXPECT_EQ(read(downloads() / "a.pdf"), "new");
  EXPECT_EQ(read(pdfs() / "a.pdf"), "moved");
  EXPECT_FALSE(fs::exists(docs()));
  EXPECT_EQ(rows("SELECT * FROM runs").size(), 1u);
}

TEST_F(FixTest, ABareNameInTheWorkingFolderWinsOverASourceFolder) {
  touch(sandbox.root() / "notes.xyz", "here");
  touch(downloads() / "notes.xyz", "source");

  const auto fix = sandbox.run_with_answers({"fix", "notes.xyz"}, "~/Docs\n");

  // The working folder's file is the one meant; it is not in a Source folder, so fix leaves it alone.
  EXPECT_EQ(fix.exit_status, 1);
  EXPECT_TRUE(contains(fix.err, "foldaway did not move ~/notes.xyz")) << fix.err;
  EXPECT_EQ(read(downloads() / "notes.xyz"), "source");
}

// A moved file that took another name on a collision is still the file by its old name, as `why` tells it.
TEST_F(FixTest, ABareNameFindsAMovedFileThatWasRenamedOnACollision) {
  touch(pdfs() / "a.pdf", "someone else's");
  touch(downloads() / "a.pdf", "mine");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  ASSERT_EQ(read(pdfs() / "a (2).pdf"), "mine");

  const auto fix = sandbox.run_with_answers({"fix", "a.pdf"}, "~/Docs\n");

  EXPECT_EQ(fix.exit_status, 0) << fix.out << fix.err;
  EXPECT_EQ(read(docs() / "a (2).pdf"), "mine");
  EXPECT_EQ(read(pdfs() / "a.pdf"), "someone else's");
}

TEST_F(FixTest, ABareNameListsARenamedMovedFileBesideANewOneInOrderOfName) {
  touch(pdfs() / "a.pdf", "someone else's");
  touch(downloads() / "a.pdf", "mine");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  touch(downloads() / "a.pdf", "new");

  const auto fix = sandbox.run_with_answers({"fix", "a.pdf"}, "~/Docs\n");

  EXPECT_EQ(fix.exit_status, 1);
  EXPECT_TRUE(contains(fix.err, "  ~/Sorted/PDFs/a (2).pdf\n  ~/Downloads/a.pdf\nNothing was moved.")) << fix.err;
  EXPECT_FALSE(contains(fix.out, "Where should it go")) << fix.out;
  EXPECT_EQ(read(downloads() / "a.pdf"), "new");
  EXPECT_FALSE(fs::exists(docs()));
}

// A Source folder that cannot be read may hold another file by the name, so one match elsewhere is not enough.
TEST_F(FixTest, ABareNameIsNotGuessedWhileASourceFolderCannotBeRead) {
  touch(downloads() / "a.pdf", "mine");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  fs::permissions(downloads(), fs::perms::none);

  const auto one = sandbox.run_with_answers({"fix", "a.pdf"}, "~/Docs\n");
  const auto none = sandbox.run_with_answers({"fix", "todo.txt"}, "~/Docs\n");
  const auto by_path = sandbox.run_with_answers({"fix", (pdfs() / "a.pdf").string()}, "\n");

  fs::permissions(downloads(), fs::perms::owner_all);
  for (const auto& fix : {one, none}) {
    EXPECT_EQ(fix.exit_status, 1);
    EXPECT_TRUE(contains(fix.err, "Source folder ~/Downloads cannot be read")) << fix.err;
    EXPECT_TRUE(contains(fix.err, "with the full path")) << fix.err;
    EXPECT_FALSE(contains(fix.err, "There is no file named")) << fix.err;
    EXPECT_FALSE(contains(fix.out, "Where should it go")) << fix.out;
  }
  EXPECT_TRUE(contains(one.err, "  ~/Sorted/PDFs/a.pdf\n")) << one.err;
  EXPECT_EQ(read(pdfs() / "a.pdf"), "mine");
  // The full path names one file, so the unread folder does not matter.
  EXPECT_TRUE(contains(by_path.out, "Where should it go")) << by_path.out << by_path.err;
}

TEST_F(FixTest, ABareNameOfALinkOrFolderInTheWorkingFolderIsNotLookedForElsewhere) {
  touch(downloads() / "linked.xyz", "source");
  touch(downloads() / "folder.xyz", "source");
  fs::create_symlink(sandbox.root() / "nowhere", sandbox.root() / "linked.xyz");
  fs::create_directory(sandbox.root() / "folder.xyz");

  for (const std::string name : {"linked.xyz", "folder.xyz"}) {
    const auto fix = sandbox.run_with_answers({"fix", name}, "~/Docs\n");

    EXPECT_EQ(fix.exit_status, 1);
    EXPECT_TRUE(contains(fix.err, "~/" + name + " is not a plain file")) << fix.err;
    EXPECT_FALSE(contains(fix.out, "Where should it go")) << fix.out;
    EXPECT_EQ(read(downloads() / name), "source");
  }
}
