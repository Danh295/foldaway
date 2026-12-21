// `foldaway undo` (ticket 08), through the real program: a new Run of kind undo moves files back along the reverse of
// an earlier Run's done Moves, skipping any file that changed or whose original path is taken, and reporting every
// skip. Each test checks the folder layout, the output, and what the database recorded.
#include <gtest/gtest.h>

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "database.hpp"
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

// The words of a command the program printed between double quotes on the line after "Receipt saved: ...", split
// on spaces: the undo command exactly as `run` printed it.
std::vector<std::string> printed_undo_command(const std::string& out) {
  const std::string marker = "\"foldaway undo";
  const std::size_t start = out.find(marker);
  if (start == std::string::npos) return {};
  const std::size_t end = out.find('"', start + 1);
  std::istringstream words(out.substr(start + 1, end - start - 1));
  std::vector<std::string> args;
  for (std::string word; words >> word;) args.push_back(word);
  return args;
}

const char* kPdfRules = R"(
[[rule]]
name = "PDFs"
destination = "~/Sorted/PDFs"
extensions = ["pdf"]
)";

struct UndoTest : ::testing::Test {
  harness::Sandbox sandbox;
  fs::path downloads() const { return sandbox.downloads(); }
  fs::path pdfs() const { return sandbox.root() / "Sorted" / "PDFs"; }
  std::vector<harness::Row> moves(const std::string& where = "1") const {
    return harness::query(sandbox.database_path(), "SELECT * FROM moves WHERE " + where + " ORDER BY id");
  }
  std::vector<harness::Row> runs() const {
    return harness::query(sandbox.database_path(), "SELECT * FROM runs ORDER BY id");
  }
  void SetUp() override { sandbox.write_rules(kPdfRules); }
};

}  // namespace

TEST_F(UndoTest, TheCommandRunPrintsPutsTheFilesBackAsItsOwnRun) {
  touch(downloads() / "a.pdf", "first");
  touch(downloads() / "b.pdf", "second");
  auto run = sandbox.run({"run"});
  ASSERT_EQ(run.exit_status, 0) << run.err;
  const std::vector<std::string> command = printed_undo_command(run.out);
  ASSERT_EQ(command, (std::vector<std::string>{"foldaway", "undo", "--run", "1"})) << run.out;

  auto undo = sandbox.run(std::vector<std::string>(command.begin() + 1, command.end()));

  EXPECT_EQ(undo.exit_status, 0) << undo.out << undo.err;
  EXPECT_EQ(read(downloads() / "a.pdf"), "first");
  EXPECT_EQ(read(downloads() / "b.pdf"), "second");
  EXPECT_FALSE(fs::exists(pdfs() / "a.pdf"));
  EXPECT_FALSE(fs::exists(pdfs() / "b.pdf"));
  EXPECT_TRUE(fs::is_directory(pdfs())) << "a destination folder foldaway made is left in place";
  EXPECT_TRUE(contains(undo.out, "~/Sorted/PDFs/a.pdf -> ~/Downloads/a.pdf\n")) << undo.out;
  EXPECT_TRUE(contains(undo.out, "Put back 2 files from Run 1.\n")) << undo.out;
  EXPECT_TRUE(contains(undo.out, "Recorded as Run 2")) << undo.out;

  const auto all_runs = runs();
  ASSERT_EQ(all_runs.size(), 2u);
  EXPECT_EQ(all_runs[1].at("kind"), "undo");
  EXPECT_EQ(all_runs[1].at("state"), "finished");
  const auto originals = moves("run_id = 1");
  ASSERT_EQ(originals.size(), 2u);
  for (const auto& m : originals) {
    EXPECT_EQ(m.at("state"), "undone");
    EXPECT_NE(m.at("undone_at"), "");
  }
  const auto reverses = moves("run_id = 2");
  ASSERT_EQ(reverses.size(), 2u);
  EXPECT_EQ(reverses[0].at("state"), "done");
  EXPECT_EQ(reverses[0].at("reverses_move_id"), originals[0].at("id"));
  EXPECT_EQ(reverses[0].at("original_path"), (pdfs() / "a.pdf").string());
  EXPECT_EQ(reverses[0].at("destination_path"), (downloads() / "a.pdf").string());
}

TEST_F(UndoTest, AFileRenamedWithACounterGoesBackUnderItsOwnName) {
  touch(downloads() / "a.pdf", "mine");
  touch(pdfs() / "a.pdf", "already there");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  ASSERT_TRUE(fs::exists(pdfs() / "a (2).pdf"));

  auto undo = sandbox.run({"undo"});

  EXPECT_EQ(undo.exit_status, 0) << undo.out << undo.err;
  EXPECT_EQ(read(downloads() / "a.pdf"), "mine");
  EXPECT_EQ(read(pdfs() / "a.pdf"), "already there");
  EXPECT_FALSE(fs::exists(pdfs() / "a (2).pdf"));
}

TEST_F(UndoTest, AnOccupiedOriginalPathIsSkippedAndReportedWhileTheRestGoBack) {
  touch(downloads() / "a.pdf", "old a");
  touch(downloads() / "b.pdf", "old b");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  touch(downloads() / "a.pdf", "newer work");

  auto undo = sandbox.run({"undo", "--run", "1"});

  EXPECT_NE(undo.exit_status, 0) << "not everything asked for was put back";
  EXPECT_EQ(read(downloads() / "a.pdf"), "newer work") << "never overwritten";
  EXPECT_EQ(read(pdfs() / "a.pdf"), "old a") << "left where it is";
  EXPECT_FALSE(fs::exists(downloads() / "a (2).pdf")) << "undo never invents a new name";
  EXPECT_EQ(read(downloads() / "b.pdf"), "old b");
  EXPECT_TRUE(contains(undo.out, "a.pdf: left where it is, original path is taken (~/Downloads/a.pdf)\n")) << undo.out;
  EXPECT_TRUE(contains(undo.out, "Put back 1 file from Run 1; 1 left where it is.\n")) << undo.out;
  EXPECT_EQ(moves("run_id = 1 AND original_path LIKE '%a.pdf'").at(0).at("state"), "done");
  const auto refused = moves("run_id = 2 AND destination_path LIKE '%a.pdf'");
  ASSERT_EQ(refused.size(), 1u);
  EXPECT_EQ(refused[0].at("state"), "failed");
  EXPECT_TRUE(contains(refused[0].at("reason"), "original path is taken")) << refused[0].at("reason");
}

TEST_F(UndoTest, NamesWithControlCharactersArePrintedEscaped) {
  touch(downloads() / "line\nbreak.pdf", "old");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  touch(downloads() / "line\nbreak.pdf", "newer");

  auto undo = sandbox.run({"undo"});

  EXPECT_TRUE(contains(undo.out, "  line\\nbreak.pdf: left where it is, original path is taken "
                                 "(~/Downloads/line\\nbreak.pdf)\n"))
      << undo.out;
}

TEST_F(UndoTest, AFileChangedSinceItWasMovedIsSkippedAndReported) {
  touch(downloads() / "a.pdf", "as moved");
  touch(downloads() / "b.pdf", "as moved");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  std::ofstream(pdfs() / "a.pdf", std::ios::app) << " and edited since";

  auto undo = sandbox.run({"undo"});

  EXPECT_NE(undo.exit_status, 0);
  EXPECT_FALSE(fs::exists(downloads() / "a.pdf"));
  EXPECT_EQ(read(pdfs() / "a.pdf"), "as moved and edited since");
  EXPECT_TRUE(fs::exists(downloads() / "b.pdf"));
  EXPECT_TRUE(contains(undo.out, "a.pdf: left where it is, file changed since it was moved\n")) << undo.out;
  EXPECT_EQ(moves("run_id = 1 AND original_path LIKE '%a.pdf'").at(0).at("state"), "done");
}

TEST_F(UndoTest, AFileReplacedByAnotherWithTheSameSizeIsSkipped) {
  touch(downloads() / "a.pdf", "same");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  fs::rename(pdfs() / "a.pdf", sandbox.root() / "elsewhere.pdf");
  touch(pdfs() / "a.pdf", "same");  // another file: same name, size and dates, different inode

  auto undo = sandbox.run({"undo"});

  EXPECT_NE(undo.exit_status, 0);
  EXPECT_FALSE(fs::exists(downloads() / "a.pdf"));
  EXPECT_TRUE(contains(undo.out, "a.pdf: left where it is, file changed since it was moved\n")) << undo.out;
}

TEST_F(UndoTest, AFileGoneSinceItWasMovedIsReported) {
  touch(downloads() / "a.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  fs::rename(pdfs() / "a.pdf", sandbox.root() / "elsewhere.pdf");

  auto undo = sandbox.run({"undo"});

  EXPECT_NE(undo.exit_status, 0);
  EXPECT_TRUE(contains(undo.out, "a.pdf: left where it is, file is no longer where it was moved\n")) << undo.out;
  EXPECT_TRUE(contains(undo.out, "Put back 0 files from Run 1; 1 left where it is.\n")) << undo.out;
  EXPECT_EQ(runs().size(), 1u) << "an undo that moved nothing leaves no Run";
}

TEST_F(UndoTest, AMissingOriginalFolderIsNotMadeAgain) {
  touch(downloads() / "a.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  fs::remove(downloads());

  auto undo = sandbox.run({"undo"});

  EXPECT_NE(undo.exit_status, 0);
  EXPECT_FALSE(fs::exists(downloads()));
  EXPECT_TRUE(fs::exists(pdfs() / "a.pdf"));
  EXPECT_TRUE(contains(undo.out, "a.pdf: left where it is, original folder is gone (~/Downloads)\n")) << undo.out;
}

TEST_F(UndoTest, UndoingTheSameRunAgainFindsNothingLeft) {
  touch(downloads() / "a.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  ASSERT_EQ(sandbox.run({"undo", "--run", "1"}).exit_status, 0);

  auto again = sandbox.run({"undo", "--run", "1"});

  EXPECT_EQ(again.exit_status, 0) << again.err;
  EXPECT_TRUE(contains(again.out, "Nothing left to undo in Run 1: its files are already put back.\n")) << again.out;
  EXPECT_TRUE(fs::exists(downloads() / "a.pdf"));
  EXPECT_EQ(runs().size(), 2u) << "no new Run";
}

TEST_F(UndoTest, BareUndoTwiceReachesTheRunBeforeAndNeverTheUndoRun) {
  touch(downloads() / "a.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);  // Run 1 moves a.pdf
  touch(downloads() / "b.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);  // Run 2 moves b.pdf

  auto first = sandbox.run({"undo"});
  EXPECT_EQ(first.exit_status, 0) << first.out << first.err;
  EXPECT_TRUE(contains(first.out, "from Run 2.")) << first.out;
  EXPECT_TRUE(fs::exists(downloads() / "b.pdf"));
  EXPECT_FALSE(fs::exists(downloads() / "a.pdf"));

  auto second = sandbox.run({"undo"});  // Run 3 is the undo; Run 1 is the one before
  EXPECT_EQ(second.exit_status, 0) << second.out << second.err;
  EXPECT_TRUE(contains(second.out, "from Run 1.")) << second.out;
  EXPECT_TRUE(fs::exists(downloads() / "a.pdf"));
  EXPECT_FALSE(fs::exists(pdfs() / "b.pdf")) << "b.pdf was not moved again";

  auto third = sandbox.run({"undo"});
  EXPECT_EQ(third.exit_status, 0);
  EXPECT_EQ(third.out, "Nothing to undo: no Run has files left to put back.\n");
  EXPECT_EQ(runs().size(), 4u);
}

TEST_F(UndoTest, AnUndoRunCannotBeUndone) {
  touch(downloads() / "a.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  ASSERT_EQ(sandbox.run({"undo"}).exit_status, 0);

  auto undo = sandbox.run({"undo", "--run", "2"});

  EXPECT_NE(undo.exit_status, 0);
  EXPECT_TRUE(contains(undo.err, "Run 2 is an undo; undoing an undo is not supported.")) << undo.err;
  EXPECT_TRUE(fs::exists(downloads() / "a.pdf"));
  EXPECT_EQ(runs().size(), 2u);
}

TEST_F(UndoTest, ARunThatDoesNotExistIsSaidPlainly) {
  touch(downloads() / "a.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);

  auto undo = sandbox.run({"undo", "--run", "7"});

  EXPECT_NE(undo.exit_status, 0);
  EXPECT_TRUE(contains(undo.err, "There is no Run 7.")) << undo.err;
  EXPECT_TRUE(fs::exists(pdfs() / "a.pdf"));
}

TEST_F(UndoTest, WithNoDatabaseThereIsNothingToUndoAndNothingIsCreated) {
  auto undo = sandbox.run({"undo"});

  EXPECT_EQ(undo.exit_status, 0) << undo.err;
  EXPECT_EQ(undo.out, "Nothing to undo: no Run has files left to put back.\n");
  EXPECT_FALSE(fs::exists(sandbox.data_folder()));
}

TEST_F(UndoTest, AnInterruptedRunIsRecoveredFirstThenUndoneWhole) {
  touch(downloads() / "a.pdf");
  touch(downloads() / "b.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  // As if the program stopped after moving b.pdf but before recording it: the Run is still running and b's Move is
  // only planned. Recovery (ticket 10), run first by undo, finds b.pdf at its destination unchanged and marks it done.
  harness::execute(sandbox.database_path(),
                   "UPDATE runs SET state = 'running', finished_at = NULL;"
                   "UPDATE moves SET state = 'planned', done_at = NULL WHERE original_path LIKE '%b.pdf';");

  auto undo = sandbox.run({"undo"});

  EXPECT_EQ(undo.exit_status, 0) << undo.out << undo.err;
  EXPECT_TRUE(contains(undo.out, "Run 1 stopped part way; settled it now:\n  b.pdf: found moved to "
                                 "~/Sorted/PDFs/b.pdf\n"))
      << undo.out;
  EXPECT_TRUE(fs::exists(downloads() / "a.pdf"));
  EXPECT_TRUE(fs::exists(downloads() / "b.pdf"));
  EXPECT_TRUE(contains(undo.out, "Put back 2 files from Run 1.\n")) << undo.out;
}

TEST_F(UndoTest, AMoveRecoveryCannotExplainIsLeftAloneByUndo) {
  touch(downloads() / "a.pdf");
  touch(downloads() / "b.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  // As above, but b.pdf changed after it moved: recovery cannot tell, so it needs review and undo leaves it.
  harness::execute(sandbox.database_path(),
                   "UPDATE runs SET state = 'running', finished_at = NULL;"
                   "UPDATE moves SET state = 'planned', done_at = NULL WHERE original_path LIKE '%b.pdf';");
  std::ofstream(pdfs() / "b.pdf", std::ios::app) << "edited";

  auto undo = sandbox.run({"undo"});

  EXPECT_NE(undo.exit_status, 0);
  EXPECT_TRUE(fs::exists(downloads() / "a.pdf"));
  EXPECT_TRUE(fs::exists(pdfs() / "b.pdf"));
  EXPECT_FALSE(fs::exists(downloads() / "b.pdf"));
  EXPECT_TRUE(contains(undo.out, "b.pdf: left alone, its move needs review")) << undo.out;
  EXPECT_TRUE(contains(undo.out, "Put back 1 file from Run 1; 1 left where it is.\n")) << undo.out;
}

TEST_F(UndoTest, AnUnsettledEarlierUndoIsNeverRetriedAndDoesNotBlockBareUndoFromEarlierRuns) {
  touch(downloads() / "a.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);  // Run 1 moves a.pdf
  touch(downloads() / "b.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);  // Run 2 moves b.pdf
  // As if an undo of Run 2 met an unexpected rename error: Run 3's reverse Move of b.pdf needs review, so b.pdf may
  // already be back. Recovery leaves it for a person (a still-planned one it settles, ticket 11); undo must not try
  // it again.
  harness::execute(sandbox.database_path(),
                   "INSERT INTO runs (id, kind, state, started_at) VALUES (3, 'undo', 'finished', 0);"
                   "INSERT INTO moves (run_id, original_path, destination_path, rule_name, rule_frozen, disk, inode, "
                   "size_bytes, modified_seconds, modified_nanoseconds, state, planned_at, reverses_move_id) "
                   "SELECT 3, destination_path, original_path, rule_name, rule_frozen, disk, inode, size_bytes, "
                   "modified_seconds, modified_nanoseconds, 'needs_review', 0, id FROM moves WHERE run_id = 2;");

  auto named = sandbox.run({"undo", "--run", "2"});
  EXPECT_NE(named.exit_status, 0);
  EXPECT_TRUE(contains(named.out, "b.pdf: left alone, an earlier undo of it stopped or needs review; it may be at "
                                  "~/Downloads/b.pdf or ~/Sorted/PDFs/b.pdf\n"))
      << named.out;
  EXPECT_TRUE(contains(named.out, "Nothing could be put back from Run 2: its one remaining file has an unknown "
                                  "outcome.\n"))
      << named.out;
  EXPECT_TRUE(fs::exists(pdfs() / "b.pdf"));

  auto bare = sandbox.run({"undo"});
  EXPECT_EQ(bare.exit_status, 0) << bare.out << bare.err;
  EXPECT_TRUE(contains(bare.out, "from Run 1.")) << bare.out;
  EXPECT_TRUE(fs::exists(downloads() / "a.pdf"));
  EXPECT_TRUE(fs::exists(pdfs() / "b.pdf"));
}

TEST_F(UndoTest, LogShowsTheUndoRunWithoutAnUndoCommandAndTheOriginalAsPutBack) {
  touch(downloads() / "a.pdf");
  touch(downloads() / "b.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  ASSERT_EQ(sandbox.run({"undo"}).exit_status, 0);

  auto log = sandbox.run({"log"});

  ASSERT_EQ(log.exit_status, 0) << log.err;
  const std::size_t second = log.out.find("\nRun 1, ");
  ASSERT_NE(second, std::string::npos) << log.out;
  const std::string undo_receipt = log.out.substr(0, second);
  const std::string sort_receipt = log.out.substr(second);
  EXPECT_TRUE(undo_receipt.starts_with("Run 2, undo, ")) << log.out;
  EXPECT_TRUE(contains(undo_receipt, ": moved 2 files\n")) << log.out;
  EXPECT_TRUE(contains(undo_receipt, "  Undid Run 1\n")) << log.out;
  EXPECT_FALSE(contains(undo_receipt, "foldaway undo")) << log.out;
  // The history stays whole: the sort Run still lists what it moved, each marked as put back.
  EXPECT_TRUE(contains(sort_receipt, ": moved 2 files\n")) << log.out;
  EXPECT_TRUE(contains(sort_receipt, "    a.pdf (put back by Run 2)\n")) << log.out;
  EXPECT_TRUE(contains(sort_receipt, "    b.pdf (put back by Run 2)\n")) << log.out;
  EXPECT_TRUE(contains(sort_receipt, "  Put back by undo: 2 files\n")) << log.out;
  EXPECT_FALSE(contains(sort_receipt, "foldaway undo")) << "nothing left to undo" << log.out;

  auto full = sandbox.run({"log", "--full"});
  ASSERT_EQ(full.exit_status, 0) << full.err;
  EXPECT_TRUE(contains(full.out, "    ~/Downloads/a.pdf -> ~/Sorted/PDFs/a.pdf (put back by Run 2)\n")) << full.out;
}

TEST_F(UndoTest, APartlyUndoneRunStillOffersUndoForWhatIsLeft) {
  touch(downloads() / "a.pdf");
  touch(downloads() / "b.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  touch(downloads() / "a.pdf", "newer");  // a.pdf cannot go back
  ASSERT_NE(sandbox.run({"undo"}).exit_status, 0);

  auto log = sandbox.run({"log"});

  const std::string sort_receipt = log.out.substr(log.out.find("\nRun 1, "));
  EXPECT_TRUE(contains(sort_receipt, ": moved 2 files\n")) << log.out;
  EXPECT_TRUE(contains(sort_receipt, "    a.pdf\n")) << log.out;
  EXPECT_TRUE(contains(sort_receipt, "    b.pdf (put back by Run 2)\n")) << log.out;
  EXPECT_TRUE(contains(sort_receipt, "  Undo: foldaway undo --run 1\n")) << log.out;
}

TEST_F(UndoTest, UndoRefusesWhileAnotherCommandHoldsTheLock) {
  touch(downloads() / "a.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  const int fd = ::open(sandbox.lock_path().c_str(), O_RDWR | O_CREAT, 0644);
  ASSERT_GE(fd, 0);
  ASSERT_EQ(::flock(fd, LOCK_EX | LOCK_NB), 0);

  auto undo = sandbox.run({"undo"});
  ::close(fd);

  EXPECT_NE(undo.exit_status, 0);
  EXPECT_TRUE(contains(undo.err, "Another foldaway command is changing files right now")) << undo.err;
  EXPECT_TRUE(fs::exists(pdfs() / "a.pdf"));
}

TEST_F(UndoTest, ARunRecordedBeforeUndoExistedIsUpgradedAndUndone) {
  // A database as ticket 07's foldaway left it (schema version 2), with one done Move of a.pdf.
  touch(pdfs() / "a.pdf", "kept");
  struct stat info {};
  ASSERT_EQ(::lstat((pdfs() / "a.pdf").c_str(), &info), 0);
  fs::create_directories(sandbox.data_folder());
  harness::execute(sandbox.database_path(), R"sql(
CREATE TABLE runs (id INTEGER PRIMARY KEY, kind TEXT NOT NULL CHECK (kind IN ('sort', 'undo', 'fix')),
  state TEXT NOT NULL CHECK (state IN ('running', 'finished', 'interrupted')), started_at INTEGER NOT NULL,
  finished_at INTEGER);
CREATE TABLE moves (id INTEGER PRIMARY KEY, run_id INTEGER NOT NULL REFERENCES runs(id),
  original_path TEXT NOT NULL, destination_path TEXT NOT NULL, rule_name TEXT NOT NULL, rule_frozen TEXT NOT NULL,
  disk INTEGER NOT NULL, inode INTEGER NOT NULL, size_bytes INTEGER NOT NULL, modified_seconds INTEGER NOT NULL,
  modified_nanoseconds INTEGER NOT NULL,
  state TEXT NOT NULL CHECK (state IN ('planned', 'done', 'failed', 'needs_review', 'undone')), reason TEXT,
  planned_at INTEGER NOT NULL, done_at INTEGER, failed_at INTEGER);
CREATE INDEX moves_by_run ON moves (run_id);
CREATE TABLE skip_counts (id INTEGER PRIMARY KEY, run_id INTEGER NOT NULL REFERENCES runs(id), reason TEXT NOT NULL,
  count INTEGER NOT NULL CHECK (count > 0));
CREATE INDEX skip_counts_by_run ON skip_counts (run_id);
CREATE TABLE skip_examples (skip_count_id INTEGER NOT NULL REFERENCES skip_counts(id), position INTEGER NOT NULL,
  name TEXT NOT NULL, PRIMARY KEY (skip_count_id, position));
PRAGMA user_version = 2;
INSERT INTO runs VALUES (1, 'sort', 'finished', 0, 0);
)sql");
  harness::execute(sandbox.database_path(),
                   "INSERT INTO moves (run_id, original_path, destination_path, rule_name, rule_frozen, disk, inode, "
                   "size_bytes, modified_seconds, modified_nanoseconds, state, planned_at, done_at) VALUES (1, '" +
                       (downloads() / "a.pdf").string() + "', '" + (pdfs() / "a.pdf").string() + "', 'PDFs', '', " +
                       std::to_string(info.st_dev) + ", " + std::to_string(info.st_ino) + ", " +
                       std::to_string(info.st_size) + ", " + std::to_string(info.st_mtimespec.tv_sec) + ", " +
                       std::to_string(info.st_mtimespec.tv_nsec) + ", 'done', 0, 0)");

  auto undo = sandbox.run({"undo", "--run", "1"});

  EXPECT_EQ(undo.exit_status, 0) << undo.out << undo.err;
  EXPECT_EQ(read(downloads() / "a.pdf"), "kept");
  EXPECT_EQ(harness::user_version(sandbox.database_path()), foldaway::Database::schema_version());
  EXPECT_EQ(moves("run_id = 1").at(0).at("state"), "undone");
}
