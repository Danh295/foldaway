// Run safety edges (ticket 09), through the real program: a held lock under the timer, a denied Source folder, one
// failing file among many, destinations foldaway cannot check, and names with control characters.
#include <gtest/gtest.h>

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <set>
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

// Takes away a folder's permissions for one scope and gives them back after, even when an assertion fails, so the
// Sandbox can still remove it.
class PermissionsTaken {
 public:
  PermissionsTaken(fs::path folder, fs::perms left) : folder_(std::move(folder)) {
    fs::permissions(folder_, left);
  }
  ~PermissionsTaken() { fs::permissions(folder_, fs::perms::owner_all); }
  PermissionsTaken(const PermissionsTaken&) = delete;
  PermissionsTaken& operator=(const PermissionsTaken&) = delete;

 private:
  fs::path folder_;
};

// Makes a file immutable for one scope: the system then refuses to rename it, as it would a file it cannot move.
class Immutable {
 public:
  explicit Immutable(fs::path file) : file_(std::move(file)) {
    if (::chflags(file_.c_str(), UF_IMMUTABLE) != 0) throw std::runtime_error("chflags failed");
  }
  ~Immutable() { ::chflags(file_.c_str(), 0); }
  Immutable(const Immutable&) = delete;
  Immutable& operator=(const Immutable&) = delete;

 private:
  fs::path file_;
};

// Holds foldaway's lock as another foldaway command would.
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

const char* kPdfRules = R"(
[[rule]]
name = "PDFs"
destination = "~/Sorted/PDFs"
extensions = ["pdf"]
)";

}  // namespace

TEST(Scheduled, AScheduledRunExitsZeroSilentlyWhenTheLockIsHeld) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");
  LockHeld lock(sandbox);

  auto result = sandbox.run({"run", "--scheduled"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_EQ(result.out, "");
  EXPECT_EQ(result.err, "");
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "report.pdf"));
}

TEST(Scheduled, AScheduledRunMovesFilesLikeAManualOne) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run({"run", "--scheduled"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(fs::exists(sandbox.root() / "Sorted" / "PDFs" / "report.pdf"));
}

TEST(Scheduled, TheScheduledFlagIsHiddenFromHelp) {
  harness::Sandbox sandbox;

  auto result = sandbox.run({"run", "--help"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "--dry-run")) << result.out;
  EXPECT_FALSE(contains(result.out, "--scheduled")) << result.out;
}

TEST(RunSafety, OneFileThatCannotMoveIsReportedAndTheRestStillMove) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "a.pdf");
  touch(sandbox.downloads() / "b.pdf");
  touch(sandbox.downloads() / "c.pdf");
  Immutable stuck(sandbox.downloads() / "b.pdf");

  auto result = sandbox.run({"run"});

  // A manual run says something went wrong (ticket 06 review, decided by the user).
  EXPECT_NE(result.exit_status, 0) << result.out;
  EXPECT_TRUE(contains(result.out, "b.pdf: left alone, move failed")) << result.out;
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "b.pdf"));
  EXPECT_TRUE(fs::exists(sandbox.root() / "Sorted" / "PDFs" / "a.pdf"));
  EXPECT_TRUE(fs::exists(sandbox.root() / "Sorted" / "PDFs" / "c.pdf"));
  EXPECT_TRUE(contains(result.out, "Moved 2 files")) << result.out;
}

TEST(RunSafety, AScheduledRunWithAFailedMoveExitsZeroAndKeepsTheRecord) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "a.pdf");
  touch(sandbox.downloads() / "b.pdf");
  Immutable stuck(sandbox.downloads() / "b.pdf");

  auto result = sandbox.run({"run", "--scheduled"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  const auto failed = harness::query(sandbox.database_path(), "SELECT reason FROM moves WHERE state = 'failed'");
  ASSERT_EQ(failed.size(), 1u);
  EXPECT_TRUE(contains(failed[0].at("reason"), "move failed")) << failed[0].at("reason");
}

TEST(RunSafety, ADeniedSourceFolderIsRecordedAsTheLastErrorAndNothingMoves) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");
  const auto before = std::chrono::system_clock::now();
  harness::Result result;
  {
    PermissionsTaken denied(sandbox.downloads(), fs::perms::none);
    result = sandbox.run({"run"});
  }

  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(contains(result.err, "Source folder ~/Downloads cannot be read: Permission denied")) << result.err;
  // Never shown as an empty folder.
  EXPECT_FALSE(contains(result.out, "Source folder ~/Downloads")) << result.out;
  EXPECT_FALSE(contains(result.out, "empty")) << result.out;
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "report.pdf"));
  const auto errors = harness::query(sandbox.database_path(), "SELECT message, at FROM last_error");
  ASSERT_EQ(errors.size(), 1u);
  EXPECT_TRUE(contains(errors[0].at("message"), "Source folder ~/Downloads cannot be read: Permission denied"))
      << errors[0].at("message");
  const auto at = std::stoll(errors[0].at("at"));
  const auto before_us =
      std::chrono::duration_cast<std::chrono::microseconds>(before.time_since_epoch()).count();
  EXPECT_GE(at, before_us);
  EXPECT_TRUE(harness::query(sandbox.database_path(), "SELECT * FROM runs").empty());
}

TEST(RunSafety, ADatabaseFromBeforeTheLastErrorGainsItsTable) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  fs::create_directories(sandbox.data_folder());
  // Version 1 as ticket 06 wrote it, with one Run in it.
  harness::execute(sandbox.database_path(), R"sql(
CREATE TABLE runs (id INTEGER PRIMARY KEY, kind TEXT NOT NULL, state TEXT NOT NULL, started_at INTEGER NOT NULL,
                   finished_at INTEGER);
CREATE TABLE moves (id INTEGER PRIMARY KEY, run_id INTEGER NOT NULL REFERENCES runs(id),
                    original_path TEXT NOT NULL, destination_path TEXT NOT NULL, rule_name TEXT NOT NULL,
                    rule_frozen TEXT NOT NULL, disk INTEGER NOT NULL, inode INTEGER NOT NULL,
                    size_bytes INTEGER NOT NULL, modified_seconds INTEGER NOT NULL,
                    modified_nanoseconds INTEGER NOT NULL, state TEXT NOT NULL, reason TEXT,
                    planned_at INTEGER NOT NULL, done_at INTEGER, failed_at INTEGER);
INSERT INTO runs (kind, state, started_at, finished_at) VALUES ('sort', 'finished', 1, 2);
PRAGMA user_version = 1;
)sql");
  harness::Result result;
  {
    PermissionsTaken denied(sandbox.downloads(), fs::perms::none);
    result = sandbox.run({"run"});
  }

  EXPECT_EQ(harness::user_version(sandbox.database_path()), foldaway::Database::schema_version());
  EXPECT_EQ(harness::query(sandbox.database_path(), "SELECT * FROM runs").size(), 1u);
  EXPECT_EQ(harness::query(sandbox.database_path(), "SELECT * FROM last_error").size(), 1u);
}

TEST(RunSafety, ALaterErrorReplacesTheLastOne) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(
sources = ["~/Downloads", "~/Desktop"]
)" + std::string(kPdfRules));
  fs::create_directories(sandbox.root() / "Desktop");
  {
    PermissionsTaken denied(sandbox.downloads(), fs::perms::none);
    sandbox.run({"run"});
  }
  {
    PermissionsTaken denied(sandbox.root() / "Desktop", fs::perms::none);
    sandbox.run({"run"});
  }

  const auto errors = harness::query(sandbox.database_path(), "SELECT message FROM last_error");
  ASSERT_EQ(errors.size(), 1u);
  EXPECT_TRUE(contains(errors[0].at("message"), "~/Desktop")) << errors[0].at("message");
}

TEST(RunSafety, ADeniedSourceFolderDoesNotStopTheOtherSourceFolders) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(
sources = ["~/Downloads", "~/Desktop"]
)" + std::string(kPdfRules));
  touch(sandbox.downloads() / "a.pdf");
  touch(sandbox.root() / "Desktop" / "b.pdf");
  harness::Result result;
  {
    PermissionsTaken denied(sandbox.downloads(), fs::perms::none);
    result = sandbox.run({"run"});
  }

  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "a.pdf"));
  EXPECT_TRUE(fs::exists(sandbox.root() / "Sorted" / "PDFs" / "b.pdf"));
  EXPECT_EQ(harness::query(sandbox.database_path(), "SELECT * FROM last_error").size(), 1u);
}

TEST(RunSafety, ADryRunWithADeniedSourceFolderRecordsNothingAndDoesNotCallItEmpty) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");
  harness::Result result;
  {
    PermissionsTaken denied(sandbox.downloads(), fs::perms::none);
    result = sandbox.run({"run", "--dry-run"});
  }

  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(contains(result.err, "Source folder ~/Downloads cannot be read")) << result.err;
  EXPECT_FALSE(contains(result.out, "Source folder ~/Downloads")) << result.out;
  EXPECT_FALSE(fs::exists(sandbox.database_path()));
}

TEST(DryRunSafety, AnEmptySourceFolderStillGetsItsHeading) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(
sources = ["~/Downloads", "~/Desktop"]
)" + std::string(kPdfRules));
  fs::create_directories(sandbox.root() / "Desktop");
  touch(sandbox.root() / "Desktop" / "b.pdf");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "Source folder ~/Downloads\n  (empty)\nSource folder ~/Desktop\n")) << result.out;
}

TEST(DryRunSafety, ControlCharactersInNamesArePrintedEscaped) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "two\nlines.pdf");
  touch(sandbox.downloads() / "bell\x07.txt");

  auto dry = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(dry.exit_status, 0) << dry.err;
  EXPECT_TRUE(contains(dry.out, "two\\nlines.pdf -> ~/Sorted/PDFs/two\\nlines.pdf")) << dry.out;
  EXPECT_TRUE(contains(dry.out, "bell\\x07.txt: left alone, no matching rule")) << dry.out;
  EXPECT_FALSE(contains(dry.out, "two\nlines")) << dry.out;
  EXPECT_FALSE(contains(dry.out, "\x07")) << dry.out;

  auto real = sandbox.run({"run"});

  EXPECT_EQ(real.exit_status, 0) << real.err;
  EXPECT_TRUE(contains(real.out, "two\\nlines.pdf -> ~/Sorted/PDFs/two\\nlines.pdf")) << real.out;
  EXPECT_TRUE(fs::exists(sandbox.root() / "Sorted" / "PDFs" / "two\nlines.pdf"));
}

TEST(DryRunSafety, ADestinationBehindALinkToAnUnpluggedDriveIsADifferentDisk) {
  harness::Sandbox sandbox;
  fs::create_directory_symlink("/Volumes", sandbox.root() / "Drives");
  ASSERT_FALSE(fs::exists("/Volumes/foldaway-test-not-plugged-in"));
  sandbox.write_rules(R"(
[[rule]]
name = "Backup"
destination = "~/Drives/foldaway-test-not-plugged-in/Sorted"
extensions = ["pdf"]
)");
  touch(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf: left alone, different disk (Rule \"Backup\")")) << result.out;
}

TEST(DryRunSafety, ADestinationFolderThatCannotBeLookedInsideIsNotPredictedFree) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");
  touch(sandbox.root() / "Sorted" / "PDFs" / "report.pdf");  // taken, but foldaway cannot see that
  harness::Result result;
  {
    PermissionsTaken closed(sandbox.root() / "Sorted" / "PDFs", fs::perms::owner_read | fs::perms::owner_write);
    result = sandbox.run({"run", "--dry-run"});
  }

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out,
                       "report.pdf: left alone, destination cannot be checked (Permission denied) (Rule \"PDFs\")"))
      << result.out;
}

TEST(DryRunSafety, ADestinationBelowAFolderThatCannotBeReadIsNotCalledADifferentDisk) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");
  fs::create_directories(sandbox.root() / "Sorted");
  harness::Result result;
  {
    PermissionsTaken closed(sandbox.root() / "Sorted", fs::perms::none);
    result = sandbox.run({"run", "--dry-run"});
  }

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf: left alone, destination cannot be checked (Permission denied)"))
      << result.out;
  EXPECT_FALSE(contains(result.out, "different disk")) << result.out;
}

TEST(RunSafety, ADestinationFolderThatCannotBeLookedInsideMovesNothingIntoIt) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");
  fs::create_directories(sandbox.root() / "Sorted" / "PDFs");
  harness::Result result;
  {
    PermissionsTaken closed(sandbox.root() / "Sorted" / "PDFs", fs::perms::owner_read | fs::perms::owner_write);
    result = sandbox.run({"run"});
  }

  EXPECT_TRUE(contains(result.out, "report.pdf: left alone, destination cannot be checked")) << result.out;
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "report.pdf"));
}

TEST(DryRunSafety, ADestinationThatIsAnotherSourceFolderByALinkIsLeftAlone) {
  harness::Sandbox sandbox;
  fs::create_directories(sandbox.root() / "Desktop");
  fs::create_directory_symlink(sandbox.root() / "Desktop", sandbox.root() / "DesktopAlias");
  sandbox.write_rules(R"(
sources = ["~/Downloads", "~/Desktop"]
[[rule]]
name = "ToDesktop"
destination = "~/DesktopAlias"
extensions = ["pdf"]
)");
  touch(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf: left alone, destination is a Source folder (Rule \"ToDesktop\")"))
      << result.out;
}

TEST(RunSafety, ADestinationThatIsAnotherSourceFolderByALinkMovesNothing) {
  harness::Sandbox sandbox;
  fs::create_directories(sandbox.root() / "Desktop");
  fs::create_directory_symlink(sandbox.root() / "Desktop", sandbox.root() / "DesktopAlias");
  sandbox.write_rules(R"(
sources = ["~/Downloads", "~/Desktop"]
[[rule]]
name = "ToDesktop"
destination = "~/DesktopAlias"
extensions = ["pdf"]
)");
  touch(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run({"run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "report.pdf"));
  EXPECT_FALSE(fs::exists(sandbox.root() / "Desktop" / "report.pdf"));
}

TEST(Scheduled, AScheduledRunExitsZeroSilentlyWhenTheLockIsHeldEvenWithABrokenRulesFile) {
  harness::Sandbox sandbox;
  sandbox.write_rules("this is not = = toml");  // another command (such as `start`) may be mid-change
  LockHeld lock(sandbox);

  auto result = sandbox.run({"run", "--scheduled"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_EQ(result.out, "");
  EXPECT_EQ(result.err, "");
}

// Ticket 12 (user decision): the problem is saved as the last error, where `status` shows it, so like everything else
// already in the record it does not fail the timer's run. It is still printed. A manual run still exits 1.
TEST(Scheduled, AScheduledRunWithABrokenRulesFileSavesItAsTheLastErrorAndExitsZero) {
  harness::Sandbox sandbox;
  sandbox.write_rules("this is not = = toml");

  auto result = sandbox.run({"run", "--scheduled"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_FALSE(result.err.empty());
  EXPECT_EQ(harness::query(sandbox.database_path(), "SELECT * FROM last_error").size(), 1u);
  EXPECT_NE(sandbox.run({"run"}).exit_status, 0);
}

// Ticket 16 (user decision): once foldaway has a data folder, a rules file that has gone missing is saved as the last
// error, as ticket 12 decided for a broken one.
TEST(Scheduled, AScheduledRunWhoseRulesFileWentMissingAfterSetupSavesItAsTheLastErrorAndExitsZero) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);  // makes the data folder and the database
  fs::remove(sandbox.rules_path());

  auto result = sandbox.run({"run", "--scheduled"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_EQ(harness::query(sandbox.database_path(), "SELECT * FROM last_error").size(), 1u);
}

// Every path under a folder, with its kind, so a test can tell that nothing at all was made or changed under it.
std::set<std::string> everything_under(const fs::path& folder) {
  std::set<std::string> found;
  for (const auto& entry : fs::recursive_directory_iterator(folder)) {
    found.insert(entry.path().string() + (entry.is_directory() ? "/" : ""));
  }
  return found;
}

// Ticket 16 (from the ticket 08 review, user decision): before setup ever ran there is nothing to record into, so a
// timer started before `foldaway start` makes nothing at all (no data folder, lock file or database). `status`
// still says why nothing happens, from the disk.
TEST(Scheduled, AScheduledRunBeforeSetupWithNoRulesFileMakesNothingAndExitsZero) {
  harness::Sandbox sandbox;
  const std::set<std::string> before = everything_under(sandbox.root());

  auto result = sandbox.run({"run", "--scheduled"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_EQ(everything_under(sandbox.root()), before);
  EXPECT_FALSE(fs::exists(sandbox.data_folder()));
  EXPECT_TRUE(contains(result.err, "No rules file yet at ")) << result.err;  // for the service's log
}

// Either half of "before setup" alone is not enough to skip the run.
TEST(Scheduled, AScheduledRunWithARulesFileButNoDataFolderYetTidiesAsUsual) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run({"run", "--scheduled"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_FALSE(fs::exists(sandbox.downloads() / "report.pdf"));
}

TEST(Scheduled, AScheduledRunWithNoRulesFileButADataFolderSavesItAsTheLastError) {
  harness::Sandbox sandbox;
  fs::create_directories(sandbox.data_folder());  // no database in it yet

  auto result = sandbox.run({"run", "--scheduled"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_EQ(harness::query(sandbox.database_path(), "SELECT * FROM last_error").size(), 1u);
}

TEST(Scheduled, AManualRunBeforeSetupWithNoRulesFileStillRefusesAndMakesNothing) {
  harness::Sandbox sandbox;
  const std::set<std::string> before = everything_under(sandbox.root());

  auto result = sandbox.run({"run"});

  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(contains(result.err, "No rules file yet at ")) << result.err;
  EXPECT_EQ(everything_under(sandbox.root()), before);
}

TEST(RunSafety, ASourceFolderThatCanBeListedButNotSearchedIsUnreadableNotFullOfBrokenFiles) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "a.pdf");
  touch(sandbox.downloads() / "b.pdf");
  harness::Result result;
  {
    // Read but no search permission: the names can be listed, but none of the files can be looked at.
    PermissionsTaken listable(sandbox.downloads(), fs::perms::owner_read);
    result = sandbox.run({"run"});
  }

  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(contains(result.err, "Source folder ~/Downloads cannot be read: Permission denied")) << result.err;
  EXPECT_FALSE(contains(result.out, "file cannot be read")) << result.out;
  EXPECT_FALSE(contains(result.out, "Source folder ~/Downloads")) << result.out;
  EXPECT_EQ(harness::query(sandbox.database_path(), "SELECT * FROM last_error").size(), 1u);
}

TEST(DryRunSafety, ADestinationThatIsASourceFolderNotMadeYetIsLeftAlone) {
  harness::Sandbox sandbox;
  // ~/Inbox is a Source folder that does not exist yet; ~/Home is a link to the home folder, so ~/Home/Inbox
  // would make it.
  fs::create_directory_symlink(sandbox.root(), sandbox.root() / "Home");
  sandbox.write_rules(R"(
sources = ["~/Downloads", "~/Inbox"]
[[rule]]
name = "ToInbox"
destination = "~/Home/Inbox"
extensions = ["pdf"]
)");
  touch(sandbox.downloads() / "report.pdf");

  auto dry = sandbox.run({"run", "--dry-run"});

  EXPECT_TRUE(contains(dry.out, "report.pdf: left alone, destination is a Source folder (Rule \"ToInbox\")"))
      << dry.out;

  auto real = sandbox.run({"run"});

  EXPECT_TRUE(contains(real.out, "report.pdf: left alone, destination is a Source folder")) << real.out;
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "report.pdf"));
  EXPECT_FALSE(fs::exists(sandbox.root() / "Inbox"));
}

TEST(RulesCheckSafety, ControlCharactersInARuleNameAreEscapedInProblems) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(
[[rule]]
name = "bad\u001b[2Jname"
)");

  auto result = sandbox.run({"rules", "check"});

  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(contains(result.err, "Rule \"bad\\x1b[2Jname\"")) << result.err;
  EXPECT_FALSE(contains(result.err, "\x1b")) << result.err;
}

// One way of escaping for every printed name and path: run, the dry run, unsorted, log and rules check.
TEST(Escaping, ABackslashInANameIsDoubledSoItDiffersFromALineBreak) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "a\\nb.pdf");  // a backslash and an n
  touch(sandbox.downloads() / "a\nb.pdf");   // a real line break
  touch(sandbox.downloads() / "c\\d.zzz");

  auto dry = sandbox.run({"run", "--dry-run"});
  auto unsorted = sandbox.run({"unsorted"});
  auto real = sandbox.run({"run"});
  auto log = sandbox.run({"log", "--full"});

  for (const std::string& out : {dry.out, real.out}) {
    EXPECT_TRUE(contains(out, "  a\\\\nb.pdf -> ~/Sorted/PDFs/a\\\\nb.pdf")) << out;
    EXPECT_TRUE(contains(out, "  a\\nb.pdf -> ~/Sorted/PDFs/a\\nb.pdf")) << out;
    EXPECT_TRUE(contains(out, "  c\\\\d.zzz: left alone, no matching rule")) << out;
  }
  EXPECT_TRUE(contains(unsorted.out, "~/Downloads/c\\\\d.zzz\n")) << unsorted.out;
  EXPECT_TRUE(contains(log.out, "~/Downloads/a\\\\nb.pdf -> ~/Sorted/PDFs/a\\\\nb.pdf\n")) << log.out;
  EXPECT_TRUE(contains(log.out, "~/Downloads/a\\nb.pdf -> ~/Sorted/PDFs/a\\nb.pdf\n")) << log.out;
  EXPECT_TRUE(contains(log.out, "no matching rule: 1 (c\\\\d.zzz)")) << log.out;
}

TEST(Escaping, LogAndUnsortedEscapeDirectionAndC1Characters) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "invoice\xE2\x80\xAE" "fdp.pdf");  // right-to-left override
  touch(sandbox.downloads() / "csi\xC2\x9B" "2J.zzz");           // a C1 control

  auto unsorted = sandbox.run({"unsorted"});
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  auto log = sandbox.run({"log"});
  auto full = sandbox.run({"log", "--full"});

  EXPECT_TRUE(contains(unsorted.out, "~/Downloads/csi\\u{9b}2J.zzz\n")) << unsorted.out;
  EXPECT_TRUE(contains(log.out, "    invoice\\u{202e}fdp.pdf\n")) << log.out;
  EXPECT_TRUE(contains(log.out, "(csi\\u{9b}2J.zzz)")) << log.out;
  EXPECT_TRUE(contains(full.out, "~/Sorted/PDFs/invoice\\u{202e}fdp.pdf\n")) << full.out;
  EXPECT_FALSE(contains(unsorted.out + log.out + full.out, "\xE2\x80\xAE")) << full.out;
  EXPECT_FALSE(contains(unsorted.out + log.out + full.out, "\xC2\x9B")) << full.out;
}

TEST(Escaping, TheRulesFilePathAndDatabaseErrorsAreEscaped) {
  harness::Sandbox sandbox("home\x1b[2Jname");

  auto created = sandbox.run({"rules", "check"});
  auto valid = sandbox.run({"rules", "check"});
  sandbox.write_rules("[[rule]]\nname = \"Broken\"\n");
  auto broken = sandbox.run({"rules", "check"});
  auto dry = sandbox.run({"run", "--dry-run"});
  fs::remove(sandbox.rules_path());
  auto missing = sandbox.run({"run", "--dry-run"});
  sandbox.write_rules(kPdfRules);
  fs::create_directories(sandbox.database_path());  // a folder where the database should be
  auto run = sandbox.run({"run"});

  EXPECT_TRUE(contains(created.out, "Created a default rules file at ")) << created.out;
  EXPECT_TRUE(contains(valid.out, "Rules file ")) << valid.out;
  EXPECT_TRUE(contains(broken.err, "problem")) << broken.err;
  EXPECT_TRUE(contains(missing.err, "No rules file yet at ")) << missing.err;
  EXPECT_TRUE(contains(run.err, "cannot open the database at ")) << run.err;
  for (const harness::Result* r : {&created, &valid, &broken, &dry, &missing, &run}) {
    EXPECT_FALSE(contains(r->out + r->err, "\x1b")) << r->out << r->err;
  }
  EXPECT_TRUE(contains(created.out, "home\\x1b[2Jname")) << created.out;
  EXPECT_TRUE(contains(valid.out, "home\\x1b[2Jname")) << valid.out;
  EXPECT_TRUE(contains(broken.err, "home\\x1b[2Jname")) << broken.err;
  EXPECT_TRUE(contains(missing.err, "home\\x1b[2Jname")) << missing.err;
  EXPECT_TRUE(contains(run.err, "home\\x1b[2Jname")) << run.err;
}

TEST(RulesCheckSafety, ADataFolderProblemEscapesThePathOnce) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"([[rule]]
name = "Inside"
destination = "~/Library/Application Support/Foldaway/a\\b"
extensions = ["pdf"]
)");

  auto result = sandbox.run({"rules", "check"});

  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(contains(result.err, "the destination \"~/Library/Application Support/Foldaway/a\\\\b\" is in")) << result.err;
}

// The data volume's firmlink: "/System/Volumes/Data/private/var/..." is the same folder as "/private/var/...", but
// not by a symbolic link, so only the folder's identity shows it.
fs::path through_data_firmlink(const fs::path& path) { return fs::path("/System/Volumes/Data") / path.relative_path(); }

TEST(RulesCheckSafety, ADestinationSpelledThroughTheDataFirmlinkIsRejected) {
  harness::Sandbox sandbox;
  if (!fs::exists(through_data_firmlink(sandbox.root()))) GTEST_SKIP() << "no data volume firmlink here";
  fs::create_directories(sandbox.data_folder());
  sandbox.write_rules("[[rule]]\nname = \"Firm\"\ndestination = \"" +
                      (through_data_firmlink(sandbox.data_folder()) / "inbox").string() +
                      "\"\nextensions = [\"pdf\"]\n");

  auto result = sandbox.run({"rules", "check"});

  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(contains(result.err, "Rule \"Firm\": the destination")) << result.err;
  EXPECT_TRUE(contains(result.err, "is in foldaway's own data folder")) << result.err;
}

TEST(RulesCheckSafety, ADestinationSpelledThroughTheDataFirmlinkIsRejectedBeforeTheDataFolderExists) {
  harness::Sandbox sandbox;
  if (!fs::exists(through_data_firmlink(sandbox.root()))) GTEST_SKIP() << "no data volume firmlink here";
  sandbox.write_rules("[[rule]]\nname = \"Firm\"\ndestination = \"" +
                      through_data_firmlink(sandbox.data_folder()).string() + "\"\nextensions = [\"pdf\"]\n");

  auto result = sandbox.run({"rules", "check"});

  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(contains(result.err, "is in foldaway's own data folder")) << result.err;
}

TEST(RunSafety, ADestinationSpelledThroughTheDataFirmlinkMovesNothing) {
  harness::Sandbox sandbox;
  if (!fs::exists(through_data_firmlink(sandbox.root()))) GTEST_SKIP() << "no data volume firmlink here";
  sandbox.write_rules("[[rule]]\nname = \"Firm\"\ndestination = \"" +
                      (through_data_firmlink(sandbox.data_folder()) / "inbox").string() +
                      "\"\nextensions = [\"pdf\"]\n");
  touch(sandbox.downloads() / "report.pdf", "precious");

  auto result = sandbox.run({"run"});

  EXPECT_TRUE(contains(result.out, "report.pdf: left alone, destination is foldaway's own data folder (Rule \"Firm\")"))
      << result.out;
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "report.pdf"));
  EXPECT_FALSE(fs::exists(sandbox.data_folder() / "inbox"));
}

TEST(RunSafety, ADeniedSourceFolderIsStillReportedWhenTheIntentRecordCannotBeWritten) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(
sources = ["~/Downloads", "~/Desktop"]
)" + std::string(kPdfRules));
  fs::create_directories(sandbox.root() / "Desktop");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);  // makes the database at its current version
  touch(sandbox.root() / "Desktop" / "report.pdf");
  fs::permissions(sandbox.database_path(), fs::perms::owner_read);
  harness::Result result;
  {
    PermissionsTaken denied(sandbox.downloads(), fs::perms::none);
    result = sandbox.run({"run"});
  }
  fs::permissions(sandbox.database_path(), fs::perms::owner_read | fs::perms::owner_write);

  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(contains(result.err, "nothing was moved")) << result.err;
  EXPECT_TRUE(contains(result.err, "Source folder ~/Downloads cannot be read")) << result.err;
  EXPECT_TRUE(fs::exists(sandbox.root() / "Desktop" / "report.pdf"));
}
