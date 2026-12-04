// `foldaway status` (ticket 12), through the real program: whether the timer's service is loaded, the last Run, the
// last error with its time, failed Moves and Moves that need review; and the last error's life cycle in `run`.
#include <gtest/gtest.h>

#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>

#include "db_reader.hpp"
#include "harness.hpp"
#include "lock.hpp"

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

// Takes away a folder's permissions for one scope and gives them back after.
class PermissionsTaken {
 public:
  PermissionsTaken(fs::path folder, fs::perms left) : folder_(std::move(folder)) { fs::permissions(folder_, left); }
  ~PermissionsTaken() { fs::permissions(folder_, fs::perms::owner_all); }
  PermissionsTaken(const PermissionsTaken&) = delete;
  PermissionsTaken& operator=(const PermissionsTaken&) = delete;

 private:
  fs::path folder_;
};

// Makes a file immutable for one scope: the system then refuses to rename it.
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

const char* kPdfRules = R"(
[[rule]]
name = "PDFs"
destination = "~/Sorted/PDFs"
extensions = ["pdf"]
)";

// The local date and time to the minute, as foldaway prints it.
std::string local_minute(std::time_t seconds) {
  std::tm parts{};
  localtime_r(&seconds, &parts);
  char text[32];
  std::strftime(text, sizeof text, "%Y-%m-%d %H:%M", &parts);
  return text;
}

}  // namespace

TEST(Status, AFreshInstallSaysNothingHasHappenedAndMakesNothing) {
  harness::Sandbox sandbox;

  const auto result = sandbox.run({"status"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "Timer: not loaded")) << result.out;
  EXPECT_TRUE(contains(result.out, "brew services start foldaway")) << result.out;
  EXPECT_TRUE(contains(result.out, "Last Run: none yet")) << result.out;
  EXPECT_TRUE(contains(result.out, "Last error: none")) << result.out;
  EXPECT_TRUE(contains(result.out, "Needs review: none")) << result.out;
  EXPECT_FALSE(fs::exists(sandbox.data_folder()));
}

TEST(Status, SaysWhenTheServiceIsLoaded) {
  harness::Sandbox sandbox;
  sandbox.set_service_exit(0);

  const auto result = sandbox.run({"status"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "Timer: loaded")) << result.out;
  EXPECT_FALSE(contains(result.out, "brew services start")) << result.out;
}

// The formula pins the service's launchd label to sh.brew.foldaway (ticket 16): `status` must ask launchd for that
// job, and name it.
TEST(Status, AsksLaunchdForTheJobTheFormulaNames) {
  harness::Sandbox sandbox;
  sandbox.set_service_exit(0);

  const auto result = sandbox.run({"status"});

  EXPECT_EQ(sandbox.launchctl_arguments(), "print\ngui/" + std::to_string(getuid()) + "/sh.brew.foldaway\n");
  EXPECT_TRUE(contains(result.out, "the Homebrew service sh.brew.foldaway runs foldaway")) << result.out;
}

TEST(Status, SaysWhenItCannotTellWhetherTheServiceIsLoaded) {
  harness::Sandbox sandbox;
  sandbox.set_service_exit(std::nullopt);  // launchctl cannot be started
  const auto unstartable = sandbox.run({"status"});
  sandbox.set_service_exit(5);  // launchctl fails for a reason other than "no such service"
  const auto failing = sandbox.run({"status"});

  EXPECT_EQ(unstartable.exit_status, 0) << unstartable.err;
  EXPECT_TRUE(contains(unstartable.out, "Timer: cannot tell")) << unstartable.out;
  EXPECT_TRUE(contains(failing.out, "Timer: cannot tell")) << failing.out;
}

TEST(Status, AfterAGoodRunShowsTheRunAndNoError) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "a.pdf");
  touch(sandbox.downloads() / "b.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);

  const auto result = sandbox.run({"status"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "Last Run: Run 1, sort, ")) << result.out;
  EXPECT_TRUE(contains(result.out, "moved 2 files")) << result.out;
  EXPECT_TRUE(contains(result.out, "Last error: none")) << result.out;
  EXPECT_TRUE(contains(result.out, "Needs review: none")) << result.out;
}

TEST(Status, AfterADeniedSourceFolderShowsTheErrorWithItsTime) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");
  {
    PermissionsTaken denied(sandbox.downloads(), fs::perms::none);
    sandbox.run({"run", "--scheduled"});
  }
  const auto at = std::stoll(harness::query(sandbox.database_path(), "SELECT at FROM last_error")[0].at("at"));

  const auto result = sandbox.run({"status"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "Last error, " + local_minute(static_cast<std::time_t>(at / 1000000)) + ":"))
      << result.out;
  EXPECT_TRUE(contains(result.out, "  Source folder ~/Downloads cannot be read: Permission denied")) << result.out;
  EXPECT_TRUE(contains(result.out, "Last Run: none yet")) << result.out;
}

// Ticket 16: the whole path under the timer, as near the real service as a test gets. macOS answers EPERM for a
// reset or denied grant, which chmod cannot make, so the test-build Filesystem gives that answer for Downloads.
TEST(Status, ATimerRunThatMacOSDeniesShowsTheErrorAndWhatToTryUnderTheLoadedService) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");
  sandbox.set_service_exit(0);  // the Homebrew service is loaded
  sandbox.deny_folder_access(sandbox.downloads());

  const auto run = sandbox.run({"run", "--scheduled"});
  const auto result = sandbox.run({"status"});

  EXPECT_EQ(run.exit_status, 0) << run.err;  // it is in the record, where `status` shows it
  EXPECT_TRUE(fs::exists(sandbox.downloads() / "report.pdf"));
  EXPECT_TRUE(contains(result.out, "Timer: loaded")) << result.out;
  EXPECT_TRUE(contains(result.out, "Last error, ")) << result.out;
  EXPECT_TRUE(contains(result.out, "  Source folder ~/Downloads cannot be read: Operation not permitted. macOS has "
                                   "not given foldaway access to it. Try running \"foldaway run\" once in a "
                                   "terminal, or grant access in System Settings > Privacy & Security\n"))
      << result.out;
}

TEST(Status, ATimerRunAfterTheGrantIsBackClearsTheDeniedPermission) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");
  sandbox.deny_folder_access(sandbox.downloads());
  ASSERT_EQ(sandbox.run({"run", "--scheduled"}).exit_status, 0);
  ASSERT_EQ(harness::query(sandbox.database_path(), "SELECT * FROM last_error").size(), 1u);
  sandbox.clear_faults();

  ASSERT_EQ(sandbox.run({"run", "--scheduled"}).exit_status, 0);
  const auto result = sandbox.run({"status"});

  EXPECT_FALSE(fs::exists(sandbox.downloads() / "report.pdf"));
  EXPECT_TRUE(contains(result.out, "Last error: none")) << result.out;
}

TEST(Status, ADeniedPermissionSaysWhatToTry) {
  // EPERM (a reset or denied macOS grant) cannot be made with chmod, so the record is written as `run` writes it.
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "a.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);  // makes the database
  harness::execute(sandbox.database_path(),
                   "INSERT INTO last_error (id, message, at) VALUES (1, 'Source folder ~/Downloads cannot be read: "
                   "Operation not permitted. macOS has not given foldaway access to it. Try running \"foldaway run\" "
                   "once in a terminal, or grant access in System Settings > Privacy & Security', 1764590400000000)");

  const auto result = sandbox.run({"status"});

  EXPECT_TRUE(contains(result.out, "Last error, " + local_minute(1764590400) + ":")) << result.out;
  EXPECT_TRUE(contains(result.out, "Operation not permitted")) << result.out;
  EXPECT_TRUE(contains(result.out, "Try running \"foldaway run\" once in a terminal, or grant access in System "
                                   "Settings"))
      << result.out;
}

TEST(Status, TheLastErrorIsStoredAsItIsAndEscapedOnceWhenShownOneLinePerFolder) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(
sources = ["~/One\nTwo\u001b[31m", "~/Desktop"]
)" + std::string(kPdfRules));
  const fs::path odd = sandbox.root() / "One\nTwo\x1b[31m";
  fs::create_directories(odd);
  fs::create_directories(sandbox.root() / "Desktop");
  {
    PermissionsTaken denied_odd(odd, fs::perms::none);
    PermissionsTaken denied_desktop(sandbox.root() / "Desktop", fs::perms::none);
    sandbox.run({"run"});
  }

  // Stored with the real characters, not escapes.
  const auto rows = harness::query(sandbox.database_path(), "SELECT hex(message) AS h FROM last_error");
  ASSERT_EQ(rows.size(), 1u);
  EXPECT_TRUE(contains(rows[0].at("h"), "4F6E650A54776F1B5B33316D")) << rows[0].at("h");  // "One\nTwo\x1b[31m"

  const auto result = sandbox.run({"status"});
  EXPECT_TRUE(contains(result.out, "\n  Source folder ~/One\\nTwo\\x1b[31m cannot be read: Permission denied\n"))
      << result.out;
  EXPECT_TRUE(contains(result.out, "\n  Source folder ~/Desktop cannot be read: Permission denied\n")) << result.out;
  EXPECT_FALSE(contains(result.out, "\x1b")) << result.out;
}

TEST(Status, ARunThatReadsEverySourceFolderClearsTheLastError) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  {
    PermissionsTaken denied(sandbox.downloads(), fs::perms::none);
    sandbox.run({"run"});
  }
  ASSERT_EQ(harness::query(sandbox.database_path(), "SELECT * FROM last_error").size(), 1u);

  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);  // nothing to move, but every Source folder was read

  EXPECT_TRUE(harness::query(sandbox.database_path(), "SELECT * FROM last_error").empty());
  EXPECT_TRUE(contains(sandbox.run({"status"}).out, "Last error: none"));
}

TEST(Status, ADryRunDoesNotClearTheLastError) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  {
    PermissionsTaken denied(sandbox.downloads(), fs::perms::none);
    sandbox.run({"run"});
  }

  ASSERT_EQ(sandbox.run({"run", "--dry-run"}).exit_status, 0);

  EXPECT_EQ(harness::query(sandbox.database_path(), "SELECT * FROM last_error").size(), 1u);
}

TEST(Status, AScheduledRunWithABrokenRulesFileSavesWhyAsTheLastError) {
  harness::Sandbox sandbox;
  sandbox.write_rules("this is not = = toml");

  const auto run = sandbox.run({"run", "--scheduled"});
  const auto result = sandbox.run({"status"});

  EXPECT_EQ(run.exit_status, 0) << run.err;
  EXPECT_TRUE(contains(result.out, "Last error, ")) << result.out;
  EXPECT_TRUE(contains(result.out, "rules.toml")) << result.out;
  EXPECT_TRUE(contains(result.out, "problem found")) << result.out;
}

// Ticket 16 (user decision): after setup, the timer's run saves a missing rules file as the last error.
TEST(Status, AScheduledRunWhoseRulesFileWentMissingAfterSetupSavesWhyAsTheLastError) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);  // makes the database
  fs::remove(sandbox.rules_path());

  ASSERT_EQ(sandbox.run({"run", "--scheduled"}).exit_status, 0);
  const auto result = sandbox.run({"status"});

  EXPECT_TRUE(contains(result.out, "Last error, ")) << result.out;
  EXPECT_TRUE(contains(result.out, "  No rules file yet at ")) << result.out;
  EXPECT_FALSE(contains(result.out, "Rules: ")) << result.out;  // said once, by the last error
}

TEST(Status, SaysTheRulesFileIsMissingWhenItWentAfterTheLastRun) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  fs::remove(sandbox.rules_path());

  const auto result = sandbox.run({"status"});

  EXPECT_TRUE(contains(result.out, "Rules: no rules file yet at ~/.config/foldaway/rules.toml")) << result.out;
  EXPECT_TRUE(contains(result.out, "Last error: none")) << result.out;
}

// Ticket 16 (user decision): before setup the timer's run records nothing, so `status` works out from the disk that
// there is no rules file, and makes nothing either.
TEST(Status, BeforeSetupSaysThereIsNoRulesFileWithoutARecord) {
  harness::Sandbox sandbox;
  ASSERT_EQ(sandbox.run({"run", "--scheduled"}).exit_status, 0);

  const auto result = sandbox.run({"status"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "Rules: no rules file yet at ~/.config/foldaway/rules.toml")) << result.out;
  EXPECT_TRUE(contains(result.out, "foldaway start")) << result.out;
  EXPECT_TRUE(contains(result.out, "Last error: none")) << result.out;
  EXPECT_FALSE(fs::exists(sandbox.data_folder()));
}

TEST(Status, SaysNothingAboutTheRulesFileWhenThereIsOne) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);

  const auto result = sandbox.run({"status"});

  EXPECT_FALSE(contains(result.out, "Rules:")) << result.out;
}

TEST(Status, AManualRunWithNoRulesFileStillMakesNothing) {
  harness::Sandbox sandbox;

  EXPECT_NE(sandbox.run({"run"}).exit_status, 0);

  EXPECT_FALSE(fs::exists(sandbox.data_folder()));
}

TEST(Status, ShowsFailedMovesOfTheLastRunFromTheRecord) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "a.pdf");
  touch(sandbox.downloads() / "b.pdf");
  {
    Immutable stuck(sandbox.downloads() / "b.pdf");
    ASSERT_EQ(sandbox.run({"run", "--scheduled"}).exit_status, 0);  // the timer says nothing about it
  }

  const auto result = sandbox.run({"status"});

  EXPECT_TRUE(contains(result.out, "moved 1 file")) << result.out;
  EXPECT_TRUE(contains(result.out, "1 file failed to move:")) << result.out;
  EXPECT_TRUE(contains(result.out, "~/Downloads/b.pdf: move failed")) << result.out;
  EXPECT_FALSE(contains(result.out, "a.pdf:")) << result.out;
}

TEST(Status, ARunWhoseOnlyMoveFailedIsKeptForStatusButHiddenFromLogAndUndo) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "b.pdf");
  harness::Result run;
  {
    Immutable stuck(sandbox.downloads() / "b.pdf");
    run = sandbox.run({"run", "--scheduled"});
  }

  EXPECT_EQ(run.exit_status, 0) << run.err;
  EXPECT_EQ(harness::query(sandbox.database_path(), "SELECT * FROM runs").size(), 1u);
  const auto status = sandbox.run({"status"});
  EXPECT_TRUE(contains(status.out, "Last Run: Run 1, sort, ")) << status.out;
  EXPECT_TRUE(contains(status.out, "moved 0 files")) << status.out;
  EXPECT_TRUE(contains(status.out, "~/Downloads/b.pdf: move failed")) << status.out;
  EXPECT_TRUE(contains(sandbox.run({"log"}).out, "No Receipts yet")) << sandbox.run({"log"}).out;
  EXPECT_TRUE(contains(sandbox.run({"undo"}).out, "Nothing to undo"));
}

TEST(Status, ListsMovesThatNeedReviewUntilResolved) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "a.pdf");
  touch(sandbox.downloads() / "b.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  harness::execute(sandbox.database_path(),
                   "UPDATE moves SET state = 'needs_review', reason = 'the system gave an unexpected error', "
                   "needs_review_at = 0;");

  const auto before = sandbox.run({"status"});
  ASSERT_EQ(sandbox.run({"review", "resolve", "1"}).exit_status, 0);
  const auto one_left = sandbox.run({"status"});
  ASSERT_EQ(sandbox.run({"review", "resolve", "2"}).exit_status, 0);
  const auto after = sandbox.run({"status"});

  EXPECT_TRUE(contains(before.out, "Needs review: 2 Moves")) << before.out;
  EXPECT_TRUE(contains(before.out, "foldaway review resolve 1")) << before.out;
  EXPECT_TRUE(contains(before.out, "foldaway review resolve 2")) << before.out;
  EXPECT_TRUE(contains(before.out, "the system gave an unexpected error")) << before.out;
  EXPECT_TRUE(contains(one_left.out, "Needs review: 1 Move whose")) << one_left.out;
  EXPECT_FALSE(contains(one_left.out, "foldaway review resolve 1")) << one_left.out;
  EXPECT_TRUE(contains(after.out, "Needs review: none")) << after.out;
}

TEST(Status, ReadingCommandsWorkWhileAnotherCommandHoldsTheLock) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "a.pdf");
  ASSERT_EQ(sandbox.run({"run"}).exit_status, 0);
  touch(sandbox.downloads() / "b.pdf");
  std::optional<foldaway::Lock> held = foldaway::Lock::try_take(sandbox.lock_path());
  ASSERT_TRUE(held);

  const auto status = sandbox.run({"status"});
  const auto log = sandbox.run({"log"});
  const auto unsorted = sandbox.run({"unsorted"});

  EXPECT_EQ(status.exit_status, 0) << status.err;
  EXPECT_TRUE(contains(status.out, "Last Run: Run 1")) << status.out;
  EXPECT_EQ(log.exit_status, 0) << log.err;
  EXPECT_EQ(unsorted.exit_status, 0) << unsorted.err;
  EXPECT_NE(sandbox.run({"run"}).exit_status, 0);  // while a file-changing command is refused
}
