// `foldaway run` (ticket 06): the journaled move, through the real program. Each test checks the folder layout and
// what the database recorded (read with a test-only reader, as there is no `log` yet).
#include <gtest/gtest.h>

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>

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

const char* kPdfRules = R"(
[[rule]]
name = "PDFs"
destination = "~/Sorted/PDFs"
extensions = ["pdf"]
)";

}  // namespace

TEST(Run, MovesAnIdleFileIntoItsDestinationAndRecordsTheMove) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf", "hello");
  struct stat before {};
  ASSERT_EQ(lstat((sandbox.downloads() / "report.pdf").c_str(), &before), 0);

  auto result = sandbox.run({"run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_FALSE(fs::exists(sandbox.downloads() / "report.pdf"));
  const fs::path moved = sandbox.root() / "Sorted" / "PDFs" / "report.pdf";
  EXPECT_EQ(read(moved), "hello");
  EXPECT_TRUE(contains(result.out, "report.pdf -> ~/Sorted/PDFs/report.pdf (Rule \"PDFs\")")) << result.out;
  EXPECT_TRUE(contains(result.out, "Moved 1 file.")) << result.out;

  const auto runs = harness::query(sandbox.database_path(), "SELECT * FROM runs");
  ASSERT_EQ(runs.size(), 1u);
  EXPECT_EQ(runs[0].at("kind"), "sort");
  EXPECT_EQ(runs[0].at("state"), "finished");
  EXPECT_NE(runs[0].at("started_at"), "");
  EXPECT_NE(runs[0].at("finished_at"), "");

  const auto moves = harness::query(sandbox.database_path(), "SELECT * FROM moves");
  ASSERT_EQ(moves.size(), 1u);
  const auto& m = moves[0];
  EXPECT_EQ(m.at("run_id"), runs[0].at("id"));
  EXPECT_EQ(m.at("original_path"), (sandbox.downloads() / "report.pdf").string());
  EXPECT_EQ(m.at("destination_path"), moved.string());
  EXPECT_EQ(m.at("rule_name"), "PDFs");
  EXPECT_TRUE(contains(m.at("rule_frozen"), "PDFs")) << m.at("rule_frozen");
  EXPECT_TRUE(contains(m.at("rule_frozen"), (sandbox.root() / "Sorted" / "PDFs").string())) << m.at("rule_frozen");
  EXPECT_TRUE(contains(m.at("rule_frozen"), "idle_hours = 24")) << m.at("rule_frozen");
  EXPECT_EQ(m.at("disk"), std::to_string(before.st_dev));
  EXPECT_EQ(m.at("inode"), std::to_string(before.st_ino));
  EXPECT_EQ(m.at("size_bytes"), "5");
  EXPECT_EQ(m.at("modified_seconds"), std::to_string(before.st_mtimespec.tv_sec));
  EXPECT_EQ(m.at("modified_nanoseconds"), std::to_string(before.st_mtimespec.tv_nsec));
  EXPECT_EQ(m.at("state"), "done");
  EXPECT_NE(m.at("planned_at"), "");
  EXPECT_NE(m.at("done_at"), "");
  EXPECT_EQ(harness::user_version(sandbox.database_path()), foldaway::Database::schema_version());
}

TEST(Run, ANameClashGetsACounterAndNothingIsOverwritten) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf", "new");
  touch(sandbox.root() / "Sorted" / "PDFs" / "report.pdf", "old");

  auto result = sandbox.run({"run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_EQ(read(sandbox.root() / "Sorted" / "PDFs" / "report.pdf"), "old");
  EXPECT_EQ(read(sandbox.root() / "Sorted" / "PDFs" / "report (2).pdf"), "new");
  EXPECT_FALSE(fs::exists(sandbox.downloads() / "report.pdf"));
  const auto moves = harness::query(sandbox.database_path(), "SELECT destination_path, state FROM moves");
  ASSERT_EQ(moves.size(), 1u);
  EXPECT_EQ(moves[0].at("destination_path"), (sandbox.root() / "Sorted" / "PDFs" / "report (2).pdf").string());
  EXPECT_EQ(moves[0].at("state"), "done");
}

TEST(Run, ANameClashIgnoresLetterCaseOnACaseInsensitiveDisk) {
  harness::Sandbox sandbox;
  touch(sandbox.root() / "probe");
  if (!fs::exists(sandbox.root() / "PROBE")) GTEST_SKIP() << "the temporary folder's disk is case-sensitive";
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf", "new");
  touch(sandbox.root() / "Sorted" / "PDFs" / "REPORT.PDF", "old");

  auto result = sandbox.run({"run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_EQ(read(sandbox.root() / "Sorted" / "PDFs" / "REPORT.PDF"), "old");
  EXPECT_EQ(read(sandbox.root() / "Sorted" / "PDFs" / "report (2).pdf"), "new");
}

TEST(Run, TwoFilesWithOneNameFromTwoSourceFoldersBothArrive) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(
sources = ["~/Downloads", "~/Desktop"]
[[rule]]
name = "PDFs"
destination = "~/Sorted/PDFs"
extensions = ["pdf"]
)");
  touch(sandbox.downloads() / "report.pdf", "one");
  touch(sandbox.root() / "Desktop" / "report.pdf", "two");

  auto result = sandbox.run({"run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_EQ(read(sandbox.root() / "Sorted" / "PDFs" / "report.pdf"), "one");
  EXPECT_EQ(read(sandbox.root() / "Sorted" / "PDFs" / "report (2).pdf"), "two");
  EXPECT_TRUE(contains(result.out, "Moved 2 files.")) << result.out;
}

TEST(Run, MissingDestinationFoldersAreMadeAndKept) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(
[[rule]]
name = "Deep"
destination = "~/Sorted/a/b/c"
extensions = ["pdf"]
)");
  touch(sandbox.downloads() / "report.pdf");

  auto first = sandbox.run({"run"});
  ASSERT_EQ(first.exit_status, 0) << first.err;
  EXPECT_TRUE(fs::is_regular_file(sandbox.root() / "Sorted" / "a" / "b" / "c" / "report.pdf"));

  // Moving the file away by hand and running again removes no folder.
  fs::rename(sandbox.root() / "Sorted" / "a" / "b" / "c" / "report.pdf", sandbox.root() / "elsewhere.pdf");
  auto second = sandbox.run({"run"});
  EXPECT_EQ(second.exit_status, 0) << second.err;
  EXPECT_TRUE(fs::is_directory(sandbox.root() / "Sorted" / "a" / "b" / "c"));
}

TEST(Run, ARunThatMovesNothingLeavesNoRun) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "notes.txt");               // no Rule matches
  std::ofstream(sandbox.downloads() / "new.pdf") << "x";  // not idle yet

  auto result = sandbox.run({"run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "Nothing moved; 2 items left alone.")) << result.out;
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "notes.txt"));
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "new.pdf"));
  if (fs::exists(sandbox.database_path())) {
    EXPECT_TRUE(harness::query(sandbox.database_path(), "SELECT * FROM runs").empty());
    EXPECT_TRUE(harness::query(sandbox.database_path(), "SELECT * FROM moves").empty());
  }
}

TEST(Run, CountsSayOneFileAndOneItem) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");
  touch(sandbox.downloads() / "notes.txt");

  auto result = sandbox.run({"run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "Moved 1 file; 1 item left alone.")) << result.out;
}

TEST(Run, ASecondFileChangingCommandRefusesWhileTheLockIsHeld) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");
  // This test process stands in for another foldaway command that is changing files.
  fs::create_directories(sandbox.data_folder());
  const int fd = open(sandbox.lock_path().c_str(), O_RDWR | O_CREAT, 0644);
  ASSERT_GE(fd, 0);
  ASSERT_EQ(flock(fd, LOCK_EX | LOCK_NB), 0);

  auto refused = sandbox.run({"run"});
  close(fd);  // lets go of the lock

  EXPECT_NE(refused.exit_status, 0);
  EXPECT_TRUE(contains(refused.err, "Another foldaway command is changing files right now")) << refused.err;
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "report.pdf"));
  EXPECT_FALSE(fs::exists(sandbox.database_path()));

  // Once it is let go, the next run goes ahead.
  auto later = sandbox.run({"run"});
  EXPECT_EQ(later.exit_status, 0) << later.err;
  EXPECT_TRUE(fs::exists(sandbox.root() / "Sorted" / "PDFs" / "report.pdf"));
}

TEST(Run, ADryRunDoesNotNeedTheLock) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");
  fs::create_directories(sandbox.data_folder());
  const int fd = open(sandbox.lock_path().c_str(), O_RDWR | O_CREAT, 0644);
  ASSERT_GE(fd, 0);
  ASSERT_EQ(flock(fd, LOCK_EX | LOCK_NB), 0);

  auto result = sandbox.run({"run", "--dry-run"});
  close(fd);

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf -> ~/Sorted/PDFs/report.pdf")) << result.out;
}

TEST(Run, ADatabaseFromANewerFoldawayIsRefusedAndNothingMoves) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");
  fs::create_directories(sandbox.data_folder());
  harness::execute(sandbox.database_path(), "PRAGMA user_version = 99");

  auto result = sandbox.run({"run"});

  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(contains(result.err, "schema version 99")) << result.err;
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "report.pdf"));
  EXPECT_EQ(harness::user_version(sandbox.database_path()), 99);
}

TEST(Run, ADatabaseWithANegativeSchemaVersionIsCalledDamagedNotNewer) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");
  fs::create_directories(sandbox.data_folder());
  harness::execute(sandbox.database_path(), "PRAGMA user_version = -1");

  auto result = sandbox.run({"run"});

  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(contains(result.err, "invalid schema version")) << result.err;
  EXPECT_FALSE(contains(result.err, "Upgrade")) << result.err;
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "report.pdf"));
}

TEST(Run, ASecondRunUsesTheSameDatabaseAndAddsARun) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "a.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  touch(sandbox.downloads() / "b.pdf");

  auto result = sandbox.run({"run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_EQ(harness::query(sandbox.database_path(), "SELECT * FROM runs").size(), 2u);
  EXPECT_EQ(harness::user_version(sandbox.database_path()), foldaway::Database::schema_version());
}

TEST(Run, ADestinationOnADifferentDiskIsLeftAloneAndNothingIsMadeThere) {
  harness::Sandbox sandbox;
  // /dev is its own small file system on every Mac (see the dry-run test of the same case).
  struct stat dev_info {}, sandbox_info {};
  ASSERT_EQ(stat("/dev", &dev_info), 0);
  ASSERT_EQ(stat(sandbox.root().c_str(), &sandbox_info), 0);
  if (dev_info.st_dev == sandbox_info.st_dev) GTEST_SKIP() << "/dev is on the same disk as the temporary folder";
  sandbox.write_rules(R"(
[[rule]]
name = "Elsewhere"
destination = "/dev/foldaway-test-destination"
extensions = ["pdf"]
)");
  touch(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run({"run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf: left alone, different disk (Rule \"Elsewhere\")")) << result.out;
  EXPECT_TRUE(contains(result.out, "Nothing moved; 1 item left alone.")) << result.out;
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "report.pdf"));
  EXPECT_FALSE(fs::exists("/dev/foldaway-test-destination"));
}

TEST(Run, FoldawaysOwnDataFolderIsNeverTidiedEvenAsASourceFolder) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(
sources = ["~/Library/Application Support/Foldaway"]
[[rule]]
name = "Everything"
destination = "~/Sorted"
name_glob = "*"
idle_hours = 0
)");
  fs::create_directories(sandbox.data_folder());
  touch(sandbox.lock_path(), "");
  touch(sandbox.data_folder() / "stray.txt");

  auto result = sandbox.run({"run"});

  EXPECT_TRUE(contains(result.err, "foldaway's own data folder")) << result.err;
  EXPECT_TRUE(fs::exists(sandbox.lock_path()));
  EXPECT_TRUE(fs::exists(sandbox.data_folder() / "stray.txt"));
  EXPECT_FALSE(fs::exists(sandbox.root() / "Sorted"));
}

TEST(Run, ADestinationThatIsFoldawaysOwnDataFolderIsRefused) {
  // SQLite deletes a file named like its own journal in that folder, so nothing may be moved there.
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(
[[rule]]
name = "Journal"
destination = "~/Library/Application Support/Foldaway"
name_glob = "*-journal"
)");
  touch(sandbox.downloads() / "foldaway.db-journal", "precious");

  auto result = sandbox.run({"run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "foldaway.db-journal: left alone, destination is foldaway's own data folder"))
      << result.out;
  EXPECT_EQ(read(sandbox.downloads() / "foldaway.db-journal"), "precious");
}

// Each spelling below reaches foldaway's own data folder or a folder below it, so nothing is moved there.
void expect_reserved_destination(const std::string& destination, const std::function<void(harness::Sandbox&)>& setup) {
  harness::Sandbox sandbox;
  setup(sandbox);
  sandbox.write_rules("[[rule]]\nname = \"Mine\"\ndestination = \"" + destination + "\"\nextensions = [\"pdf\"]\n");
  touch(sandbox.downloads() / "report.pdf", "precious");

  auto result = sandbox.run({"run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf: left alone, destination is foldaway's own data folder (Rule \"Mine\")"))
      << destination << "\n" << result.out;
  EXPECT_EQ(read(sandbox.downloads() / "report.pdf"), "precious");
}

TEST(Run, UnsortedNeverListsFoldawaysOwnFiles) {
  harness::Sandbox sandbox;
  sandbox.write_rules("sources = [\"~/Library/Application Support/Foldaway\"]\n");
  fs::create_directories(sandbox.data_folder());
  touch(sandbox.lock_path(), "");

  auto result = sandbox.run({"unsorted"});

  EXPECT_FALSE(contains(result.out, "foldaway.lock")) << result.out;
  EXPECT_TRUE(contains(result.err, "foldaway's own data folder")) << result.err;
}

TEST(Run, ALockFileThatIsALinkIsNotFollowed) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");
  fs::create_directories(sandbox.data_folder());
  fs::create_symlink(sandbox.root() / "elsewhere.lock", sandbox.lock_path());

  auto result = sandbox.run({"run"});

  EXPECT_NE(result.exit_status, 0);
  EXPECT_FALSE(fs::exists(sandbox.root() / "elsewhere.lock"));
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "report.pdf"));
}

TEST(Run, ADestinationBelowTheDataFolderIsRefused) {
  expect_reserved_destination("~/Library/Application Support/Foldaway/foldaway.db-journal", [](harness::Sandbox&) {});
}

TEST(Run, ADestinationSpellingTheDataFolderInOtherLetterCaseIsRefused) {
  expect_reserved_destination("~/library/application support/FOLDAWAY/inbox", [](harness::Sandbox&) {});
}

TEST(Run, ADestinationReachingTheDataFolderThroughALinkIsRefused) {
  expect_reserved_destination("~/Shortcut/inbox", [](harness::Sandbox& sandbox) {
    fs::create_directories(sandbox.data_folder());
    fs::create_directory_symlink(sandbox.data_folder(), sandbox.root() / "Shortcut");
  });
}

TEST(Run, ADestinationReachingTheDataFoldersParentThroughALinkIsRefused) {
  expect_reserved_destination("~/AppSupport/Foldaway", [](harness::Sandbox& sandbox) {
    fs::create_directories(sandbox.data_folder().parent_path());
    fs::create_directory_symlink(sandbox.data_folder().parent_path(), sandbox.root() / "AppSupport");
  });
}

TEST(Run, ADestinationReachingASubfolderOfTheDataFolderThroughALinkIsRefused) {
  expect_reserved_destination("~/Alias", [](harness::Sandbox& sandbox) {
    fs::create_directories(sandbox.data_folder() / "nested");
    fs::create_directory_symlink(sandbox.data_folder() / "nested", sandbox.root() / "Alias");
  });
}

TEST(Run, ADestinationBesideTheDataFolderIsAllowed) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(
[[rule]]
name = "Near"
destination = "~/Library/Application Support/Foldaway Sorted"
extensions = ["pdf"]
)");
  touch(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run({"run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(fs::exists(sandbox.root() / "Library" / "Application Support" / "Foldaway Sorted" / "report.pdf"))
      << result.out;
}

TEST(Run, WithNoRulesFileMovesNothingAndSaysHowToMakeOne) {
  harness::Sandbox sandbox;  // no rules file
  touch(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run({"run"});

  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(contains(result.err, "foldaway rules check")) << result.err;
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "report.pdf"));
  EXPECT_FALSE(fs::exists(sandbox.rules_path()));
  EXPECT_FALSE(fs::exists(sandbox.root() / "Library"));
}
