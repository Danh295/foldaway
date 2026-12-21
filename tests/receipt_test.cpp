// The Receipt and `log` (ticket 07), through the real program: what moved and where, grouped by Rule, what was left
// alone and why, the exact undo command, and the count-only notification after a Run that moved files.
#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "db_reader.hpp"
#include "harness.hpp"
#include "notify.hpp"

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

// The output with each Receipt's first line (which holds the local date and time) left out.
std::string without_headings(const std::string& text) {
  std::istringstream in(text);
  std::string line, kept;
  while (std::getline(in, line)) {
    if (line.starts_with("Run ")) continue;
    kept += line + "\n";
  }
  return kept;
}

const char* kTwoRules = R"(
[[rule]]
name = "PDFs"
destination = "~/Sorted/PDFs"
extensions = ["pdf"]

[[rule]]
name = "Images"
destination = "~/Sorted/Images"
extensions = ["png"]
)";

}  // namespace

TEST(Receipt, EightFilesAreGroupedByRuleWithWhatWasLeftAloneAndTheUndoCommand) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kTwoRules);
  for (const char* name : {"a.pdf", "b.pdf", "c.pdf", "d.pdf", "e.pdf", "f.pdf"}) touch(sandbox.downloads() / name);
  touch(sandbox.downloads() / "cat.png");
  touch(sandbox.downloads() / "dog.png");
  touch(sandbox.downloads() / "notes.txt");
  touch(sandbox.downloads() / "todo.txt");
  fs::create_directory(sandbox.downloads() / "Projects");
  touch(sandbox.root() / "Sorted" / "PDFs" / "a.pdf", "already there");

  auto run = sandbox.run({"run"});
  ASSERT_EQ(run.exit_status, 0) << run.err;
  EXPECT_TRUE(contains(run.out, "Moved 8 files; 3 items left alone.\n")) << run.out;
  EXPECT_TRUE(contains(run.out, "Receipt saved: \"foldaway log\" shows it.\n\"foldaway undo --run 1\" puts "
                                "these files back.\n"))
      << run.out;

  auto log = sandbox.run({"log"});
  EXPECT_EQ(log.exit_status, 0) << log.err;
  EXPECT_TRUE(log.out.starts_with("Run 1, ")) << log.out;
  EXPECT_TRUE(contains(log.out, ": moved 8 files, left 3 items alone\n")) << log.out;
  EXPECT_EQ(without_headings(log.out),
            "  Rule \"PDFs\", 6 files to ~/Sorted/PDFs:\n"
            "    a.pdf -> a (2).pdf\n"
            "    b.pdf\n"
            "    c.pdf\n"
            "    d.pdf\n"
            "    e.pdf\n"
            "    +1 more\n"
            "  Rule \"Images\", 2 files to ~/Sorted/Images:\n"
            "    cat.png\n"
            "    dog.png\n"
            "  Left alone:\n"
            "    no matching rule: 2 (notes.txt, todo.txt)\n"
            "    wrong kind of item: 1 (Projects (folder))\n"
            "  Undo: foldaway undo --run 1\n");

  auto full = sandbox.run({"log", "--full"});
  EXPECT_EQ(full.exit_status, 0) << full.err;
  EXPECT_EQ(without_headings(full.out),
            "  Rule \"PDFs\", 6 files to ~/Sorted/PDFs:\n"
            "    ~/Downloads/a.pdf -> ~/Sorted/PDFs/a (2).pdf\n"
            "    ~/Downloads/b.pdf -> ~/Sorted/PDFs/b.pdf\n"
            "    ~/Downloads/c.pdf -> ~/Sorted/PDFs/c.pdf\n"
            "    ~/Downloads/d.pdf -> ~/Sorted/PDFs/d.pdf\n"
            "    ~/Downloads/e.pdf -> ~/Sorted/PDFs/e.pdf\n"
            "    ~/Downloads/f.pdf -> ~/Sorted/PDFs/f.pdf\n"
            "  Rule \"Images\", 2 files to ~/Sorted/Images:\n"
            "    ~/Downloads/cat.png -> ~/Sorted/Images/cat.png\n"
            "    ~/Downloads/dog.png -> ~/Sorted/Images/dog.png\n"
            "  Left alone:\n"
            "    no matching rule: 2 (notes.txt, todo.txt)\n"
            "    wrong kind of item: 1 (Projects (folder))\n"
            "  Undo: foldaway undo --run 1\n");
}

// Whether each text appears in out, after the one before it.
bool in_order(const std::string& out, const std::vector<std::string>& texts) {
  std::size_t from = 0;
  for (const std::string& text : texts) {
    const std::size_t at = out.find(text, from);
    if (at == std::string::npos) return false;
    from = at + text.size();
  }
  return true;
}

TEST(Receipt, FilesAreListedLetterCaseIgnoredInTheDryRunTheRunAndTheLog) {
  harness::Sandbox sandbox;
  sandbox.write_rules("[[rule]]\nname = \"Everything\"\ndestination = \"~/Sorted\"\n");
  for (const char* name : {"Zoom.pkg", "photos.zip", "Screenshot 1.png", "lecture-notes.pdf"}) {
    touch(sandbox.downloads() / name);
  }
  const std::vector<std::string> order = {"lecture-notes.pdf", "photos.zip", "Screenshot 1.png", "Zoom.pkg"};

  auto dry = sandbox.run({"run", "--dry-run"});
  ASSERT_EQ(dry.exit_status, 0) << dry.err;
  EXPECT_TRUE(in_order(dry.out, order)) << dry.out;

  auto run = sandbox.run({"run"});
  ASSERT_EQ(run.exit_status, 0) << run.err;
  EXPECT_TRUE(in_order(run.out, order)) << run.out;

  auto log = sandbox.run({"log"});
  ASSERT_EQ(log.exit_status, 0) << log.err;
  EXPECT_EQ(without_headings(log.out),
            "  Rule \"Everything\", 4 files to ~/Sorted:\n"
            "    lecture-notes.pdf\n"
            "    photos.zip\n"
            "    Screenshot 1.png\n"
            "    Zoom.pkg\n"
            "  Undo: foldaway undo --run 1\n");
}

TEST(Receipt, TwoHundredFilesStayShortAndFullListsEveryOne) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kTwoRules);
  for (int i = 0; i < 200; ++i) {
    char name[32];
    std::snprintf(name, sizeof name, "file%03d.pdf", i);
    touch(sandbox.downloads() / name);
  }
  for (int i = 0; i < 7; ++i) touch(sandbox.downloads() / ("note" + std::to_string(i) + ".txt"));

  auto run = sandbox.run({"run"});
  ASSERT_EQ(run.exit_status, 0) << run.err;
  EXPECT_TRUE(contains(run.out, "Moved 200 files; 7 items left alone.\n")) << run.out;

  auto log = sandbox.run({"log"});
  EXPECT_EQ(log.exit_status, 0) << log.err;
  EXPECT_EQ(without_headings(log.out),
            "  Rule \"PDFs\", 200 files to ~/Sorted/PDFs:\n"
            "    file000.pdf\n"
            "    file001.pdf\n"
            "    file002.pdf\n"
            "    file003.pdf\n"
            "    file004.pdf\n"
            "    +195 more\n"
            "  Left alone:\n"
            "    no matching rule: 7 (note0.txt, note1.txt, note2.txt, +4 more)\n"
            "  Undo: foldaway undo --run 1\n");

  auto full = sandbox.run({"log", "--full"});
  EXPECT_EQ(full.exit_status, 0) << full.err;
  for (int i = 0; i < 200; ++i) {
    char line[96];
    std::snprintf(line, sizeof line, "    ~/Downloads/file%03d.pdf -> ~/Sorted/PDFs/file%03d.pdf\n", i, i);
    EXPECT_TRUE(contains(full.out, line)) << line;
  }
  EXPECT_FALSE(contains(full.out, "more\n")) << full.out;
}

TEST(Receipt, LogListsReceiptsNewestFirst) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kTwoRules);
  touch(sandbox.downloads() / "one.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  touch(sandbox.downloads() / "two.png");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);

  auto log = sandbox.run({"log"});

  EXPECT_EQ(log.exit_status, 0) << log.err;
  const auto second = log.out.find("Run 2, ");
  const auto first = log.out.find("Run 1, ");
  ASSERT_NE(second, std::string::npos) << log.out;
  ASSERT_NE(first, std::string::npos) << log.out;
  EXPECT_LT(second, first) << log.out;
  EXPECT_TRUE(contains(log.out, ": moved 1 file\n")) << log.out;
  EXPECT_TRUE(contains(log.out, "  Undo: foldaway undo --run 2\n")) << log.out;
  EXPECT_TRUE(contains(log.out, "  Undo: foldaway undo --run 1\n")) << log.out;
}

TEST(Receipt, ARunThatMovesNothingSavesNoSkipCountsAndLeavesNoReceipt) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kTwoRules);
  touch(sandbox.downloads() / "notes.txt");

  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  auto log = sandbox.run({"log"});

  EXPECT_EQ(log.exit_status, 0) << log.err;
  EXPECT_EQ(log.out, "No Receipts yet: no Run has moved a file.\n");
  if (fs::exists(sandbox.database_path())) {
    EXPECT_TRUE(harness::query(sandbox.database_path(), "SELECT * FROM skip_counts").empty());
    EXPECT_TRUE(harness::query(sandbox.database_path(), "SELECT * FROM skip_examples").empty());
  }
}

TEST(Receipt, LogBeforeAnyRunMakesNoDatabase) {
  harness::Sandbox sandbox;

  auto log = sandbox.run({"log"});

  EXPECT_EQ(log.exit_status, 0) << log.err;
  EXPECT_EQ(log.out, "No Receipts yet: no Run has moved a file.\n");
  EXPECT_FALSE(fs::exists(sandbox.data_folder()));
}

TEST(Receipt, SkipCountsAreSavedWithTheRun) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kTwoRules);
  touch(sandbox.downloads() / "one.pdf");
  for (const char* name : {"a.txt", "b.txt", "c.txt", "d.txt"}) touch(sandbox.downloads() / name);

  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);

  const auto counts = harness::query(sandbox.database_path(), "SELECT * FROM skip_counts");
  ASSERT_EQ(counts.size(), 1u);
  EXPECT_EQ(counts[0].at("run_id"), "1");
  EXPECT_EQ(counts[0].at("reason"), "no matching rule");
  EXPECT_EQ(counts[0].at("count"), "4");
  const auto examples =
      harness::query(sandbox.database_path(), "SELECT name FROM skip_examples ORDER BY position");
  ASSERT_EQ(examples.size(), 3u);
  EXPECT_EQ(examples[0].at("name"), "a.txt");
  EXPECT_EQ(examples[2].at("name"), "c.txt");
}

// A Run whose only Move is still planned may have moved its file (the rename can happen and its record then fail),
// so it is listed as not settled rather than hidden; a Run none of whose Moves happened is not listed.
TEST(Receipt, ARunWithOnlyAPlannedMoveIsListedAndOneWithOnlyFailedMovesIsNot) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kTwoRules);
  touch(sandbox.downloads() / "one.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  const std::string move =
      "INSERT INTO moves (run_id, original_path, destination_path, rule_name, rule_frozen, disk, inode, size_bytes, "
      "modified_seconds, modified_nanoseconds, state, planned_at) VALUES ";
  harness::execute(sandbox.database_path(),
                   "INSERT INTO runs (id, kind, state, started_at) VALUES (2, 'sort', 'running', 0);" + move +
                       "(2, '/a/two.pdf', '/b/two.pdf', 'PDFs', '', 1, 1, 1, 0, 0, 'planned', 0);"
                       "INSERT INTO runs (id, kind, state, started_at) VALUES (3, 'sort', 'running', 0);" +
                       move + "(3, '/a/three.pdf', '/b/three.pdf', 'PDFs', '', 1, 2, 1, 0, 0, 'failed', 0);");

  auto log = sandbox.run({"log"});

  EXPECT_EQ(log.exit_status, 0) << log.err;
  EXPECT_TRUE(log.out.starts_with("Run 2, ")) << log.out;
  EXPECT_TRUE(contains(log.out, ": moved 0 files (not finished: still going, or stopped part way)\n")) << log.out;
  EXPECT_TRUE(contains(log.out, "  Not settled yet: 1 file planned but not recorded as moved\n")) << log.out;
  EXPECT_TRUE(contains(log.out, "Run 1, ")) << log.out;
  EXPECT_FALSE(contains(log.out, "Run 3")) << log.out;
}

TEST(Receipt, ARunThatHasNotFinishedSaysSoAndCountsItsUnsettledMoves) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kTwoRules);
  touch(sandbox.downloads() / "one.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  harness::execute(sandbox.database_path(),
                   "UPDATE runs SET state = 'running', finished_at = NULL;"
                   "INSERT INTO moves (run_id, original_path, destination_path, rule_name, rule_frozen, disk, inode, "
                   "size_bytes, modified_seconds, modified_nanoseconds, state, planned_at) "
                   "VALUES (1, '/a/two.pdf', '/b/two.pdf', 'PDFs', '', 1, 1, 1, 0, 0, 'planned', 0);");

  auto log = sandbox.run({"log"});

  EXPECT_EQ(log.exit_status, 0) << log.err;
  EXPECT_TRUE(contains(log.out, ": moved 1 file (not finished: still going, or stopped part way)\n")) << log.out;
  EXPECT_TRUE(contains(log.out, "  Not settled yet: 1 file planned but not recorded as moved\n")) << log.out;
}

// An unfinished Run has not saved its Skip counts yet, but its refused Moves are in the Journal with their reasons.
TEST(Receipt, AnUnfinishedRunShowsTheMovesItRefusedSoFar) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kTwoRules);
  touch(sandbox.downloads() / "one.pdf");
  touch(sandbox.downloads() / "notes.txt");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  harness::execute(sandbox.database_path(),
                   "UPDATE runs SET state = 'running', finished_at = NULL;"
                   "DELETE FROM skip_examples; DELETE FROM skip_counts;"
                   "INSERT INTO moves (run_id, original_path, destination_path, rule_name, rule_frozen, disk, inode, "
                   "size_bytes, modified_seconds, modified_nanoseconds, state, reason, planned_at) "
                   "VALUES (1, '/a/two.pdf', '/b/two.pdf', 'PDFs', '', 1, 1, 1, 0, 0, 'failed', "
                   "'folder changed since planning (the Source folder)', 0);");

  auto log = sandbox.run({"log"});

  EXPECT_EQ(log.exit_status, 0) << log.err;
  EXPECT_TRUE(contains(log.out, ": moved 1 file, left 1 item alone (not finished")) << log.out;
  EXPECT_TRUE(contains(log.out, "  Left alone so far:\n    folder changed since planning: 1 (two.pdf (the Source "
                                "folder))\n"))
      << log.out;
}

TEST(Receipt, ControlCharactersInNamesAreShownEscaped) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kTwoRules);
  touch(sandbox.downloads() / "two\nlines.pdf");
  touch(sandbox.downloads() / "bell\a.txt");

  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  auto log = sandbox.run({"log"});
  auto full = sandbox.run({"log", "--full"});

  EXPECT_TRUE(contains(log.out, "    two\\nlines.pdf\n")) << log.out;
  EXPECT_TRUE(contains(log.out, "no matching rule: 1 (bell\\x07.txt)\n")) << log.out;
  EXPECT_TRUE(contains(full.out, "    ~/Downloads/two\\nlines.pdf -> ~/Sorted/PDFs/two\\nlines.pdf\n")) << full.out;
  EXPECT_FALSE(contains(log.out + full.out, "\a")) << log.out;
}

TEST(Notification, ARunThatMovedFilesNotifiesWithOnlyTheCount) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kTwoRules);
  touch(sandbox.downloads() / "secret-name.pdf");
  touch(sandbox.downloads() / "other.png");

  auto run = sandbox.run({"run"});

  ASSERT_EQ(run.exit_status, 0) << run.err;
  EXPECT_EQ(read(sandbox.notification_path()), "foldaway: Moved 2 files. Run \"foldaway log\" to see them.\n");
}

TEST(Notification, NoNotificationWhenNothingMovedOrOnADryRun) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kTwoRules);
  touch(sandbox.downloads() / "notes.txt");
  touch(sandbox.downloads() / "report.pdf");

  ASSERT_EQ(sandbox.run({"run", "--dry-run"}).exit_status, 0);
  EXPECT_FALSE(fs::exists(sandbox.notification_path()));

  fs::remove(sandbox.downloads() / "report.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  EXPECT_FALSE(fs::exists(sandbox.notification_path()));
}

TEST(Notification, AFailedNotificationNeverFailsTheRun) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kTwoRules);
  touch(sandbox.downloads() / "report.pdf");
  // The notification cannot be written: its path is a folder.
  fs::create_directories(sandbox.notification_path());

  auto run = sandbox.run({"run"});

  EXPECT_EQ(run.exit_status, 0) << run.err;
  EXPECT_TRUE(fs::exists(sandbox.root() / "Sorted" / "PDFs" / "report.pdf"));
  EXPECT_EQ(run.err, "");
}

// When saving the record fails part way, the Moves recorded so far are kept (log shows the Run as not finished), so
// the banner says the record is incomplete, never that nothing was saved.
TEST(Notification, AFailedSaveSaysTheRecordIsIncomplete) {
  EXPECT_EQ(foldaway::moved_notification_text(3, false), "Moved 3 files, but the record of the Run could not be fully saved.");
  EXPECT_EQ(foldaway::moved_notification_text(1, true), "Moved 1 file. Run \"foldaway log\" to see it.");
}
