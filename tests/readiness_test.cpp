// Unfinished downloads (ticket 05), through the real program. The names come from the prototype re-check in
// docs/research/09-prototype-verdict.md: Brave's hidden ".com.brave.Browser.XXXXXX" file was observed; Chrome's
// ".crdownload", Safari's ".download" and Firefox's ".part" are general knowledge.
#include <gtest/gtest.h>

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/xattr.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#include "harness.hpp"

namespace {
namespace fs = std::filesystem;

bool contains(const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; }

void touch(const fs::path& p, const std::string& text = "x") {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << text;
}

// A Rule that matches every name with an idle time of 0, so only readiness can keep a file in place (and the
// readiness check is shown to apply even at idle_hours = 0).
const char* kEverythingRules = R"(
[[rule]]
name = "Everything"
destination = "~/Sorted"
name_glob = "*"
idle_hours = 0
)";

}  // namespace

TEST(Readiness, UnfinishedDownloadNamesAreLeftAloneAsStillDownloading) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kEverythingRules);
  const char* names[] = {"movie.mp4.crdownload", "report.pdf.download", "song.mp3.part", "big.iso.partial",
                         "setup.tmp", "OLD.ZIP.CRDOWNLOAD", ".com.brave.Browser.aB3xYz", ".com.google.Chrome.Qw12Er"};
  for (const char* name : names) touch(sandbox.downloads() / name);

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  for (const char* name : names) {
    EXPECT_TRUE(contains(result.out, std::string(name) + ": left alone, still downloading")) << name << "\n"
                                                                                             << result.out;
  }
  EXPECT_TRUE(contains(result.out, "0 files would move; 8 items left alone.")) << result.out;
}

TEST(Readiness, SafarisDownloadBundleIsStillDownloadingNotAFolder) {
  // Safari keeps an unfinished download in a "name.download" folder.
  harness::Sandbox sandbox;
  sandbox.write_rules(kEverythingRules);
  fs::create_directories(sandbox.downloads() / "report.pdf.download");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf.download: left alone, still downloading")) << result.out;
}

TEST(Readiness, NamesThatOnlyLookSimilarAreNotUnfinished) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kEverythingRules);
  touch(sandbox.downloads() / "partial-notes.txt");
  touch(sandbox.downloads() / "tmp.txt");
  touch(sandbox.downloads() / ".com.example");  // not .com.<vendor>.<Browser>.<something>
  fs::create_directories(sandbox.downloads() / "build.tmp");  // a folder: only Safari's ".download" counts
  fs::create_symlink("partial-notes.txt", sandbox.downloads() / "notes.part");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_FALSE(contains(result.out, "still downloading")) << result.out;
  EXPECT_TRUE(contains(result.out, "build.tmp: left alone, wrong kind of item (folder)")) << result.out;
  EXPECT_TRUE(contains(result.out, "notes.part: left alone, wrong kind of item (symbolic link)")) << result.out;
  EXPECT_TRUE(contains(result.out, "3 files would move")) << result.out;
}

TEST(Readiness, FileWithTheEarliestModifiedTimeTheDiskHoldsIsChecked) {
  // Joining seconds and nanoseconds into one number overflowed for this date (found by review, caught by UBSan).
  harness::Sandbox sandbox;
  sandbox.write_rules(kEverythingRules);
  const fs::path old = sandbox.downloads() / "old.zip";
  touch(old);
  const timespec times[2] = {{0, UTIME_OMIT}, {-9223372037, 0}};
  struct stat info {};
  if (utimensat(AT_FDCWD, old.c_str(), times, 0) != 0 || stat(old.c_str(), &info) != 0 ||
      info.st_mtimespec.tv_sec != -9223372037) {
    GTEST_SKIP() << "the temporary folder's disk cannot hold this date";
  }

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "old.zip -> ~/Sorted/old.zip")) << result.out;
}

TEST(Readiness, UnsortedDoesNotWaitForTheCheck) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kEverythingRules);
  sandbox.set_settle_seconds(10);
  touch(sandbox.downloads() / "report.pdf");  // matched, so a dry run would wait

  const auto start = std::chrono::steady_clock::now();
  auto result = sandbox.run({"unsorted"});
  const auto took = std::chrono::steady_clock::now() - start;

  EXPECT_EQ(result.exit_status, 0) << result.err;
  // Under the default 3-second wait too, so the test holds even in a build whose program ignores the harness's
  // setting.
  EXPECT_LT(took, std::chrono::seconds(2));
}

TEST(Readiness, HiddenBrowserTempNameIgnoresLetterCase) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kEverythingRules);
  touch(sandbox.downloads() / ".COM.Vendor.Browser.abc");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, ".COM.Vendor.Browser.abc: left alone, still downloading")) << result.out;
}

TEST(Readiness, FileBeingWrittenUnderItsFinalNameIsStillDownloading) {
  // The program's real wait (shortened to 1 second) with a file growing all through it.
  harness::Sandbox sandbox;
  sandbox.write_rules(kEverythingRules);
  sandbox.set_settle_seconds(1);
  touch(sandbox.downloads() / "growing.zip");
  touch(sandbox.downloads() / "quiet.zip");
  std::atomic<bool> stop{false};
  std::thread writer([&] {
    std::ofstream out(sandbox.downloads() / "growing.zip", std::ios::binary | std::ios::app);
    while (!stop) {
      out << "more" << std::flush;
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
  });

  auto result = sandbox.run({"run", "--dry-run"});
  stop = true;
  writer.join();

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "growing.zip: left alone, still downloading (changed while being checked)"))
      << result.out;
  EXPECT_TRUE(contains(result.out, "quiet.zip -> ~/Sorted/quiet.zip")) << result.out;
}

TEST(Readiness, BravesHiddenTempFileIsPlannedOnceItBecomesTheFinalName) {
  // As observed: the temp file is already at full size and carries the quarantine attribute while unfinished,
  // then is renamed to the final name. Only the name decides, not the size or the quarantine attribute.
  harness::Sandbox sandbox;
  sandbox.write_rules(kEverythingRules);
  const fs::path temp = sandbox.downloads() / ".com.brave.Browser.k2Lm9P";
  touch(temp, std::string(13264, 'x'));
  fs::permissions(temp, fs::perms::owner_read | fs::perms::owner_write);
  const std::string quarantine = "0081;6740a1b2;Brave;";
  ASSERT_EQ(setxattr(temp.c_str(), "com.apple.quarantine", quarantine.data(), quarantine.size(), 0, 0), 0);

  auto before = sandbox.run({"run", "--dry-run"});
  EXPECT_EQ(before.exit_status, 0) << before.err;
  EXPECT_TRUE(contains(before.out, ".com.brave.Browser.k2Lm9P: left alone, still downloading")) << before.out;
  EXPECT_TRUE(contains(before.out, "0 files would move")) << before.out;

  fs::rename(temp, sandbox.downloads() / "photo.zip");
  const std::string finished = "0281;6740a1b2;Brave;0A1B2C3D-0000-0000-0000-000000000000";
  ASSERT_EQ(setxattr((sandbox.downloads() / "photo.zip").c_str(), "com.apple.quarantine", finished.data(),
                     finished.size(), 0, 0),
            0);
  auto after = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(after.exit_status, 0) << after.err;
  EXPECT_TRUE(contains(after.out, "photo.zip -> ~/Sorted/photo.zip (Rule \"Everything\")")) << after.out;
  EXPECT_FALSE(contains(after.out, "still downloading")) << after.out;
}

// Ticket 38: the readiness check's wait is said on standard error, so a Run in a terminal does not look as if it has
// hung; standard output keeps only the result. run_with_answers makes the program take its standard input and error as
// a terminal (FOLDAWAY_TEST_ASSUME_TERMINAL).
const char* kWaitLine = "Checking that files have finished downloading...\n";

TEST(Readiness, RunInATerminalSaysItIsWaitingBeforeTheCheck) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kEverythingRules);
  sandbox.set_settle_seconds(1);
  touch(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run_with_answers({"run"}, "");

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_EQ(result.err, kWaitLine);
  EXPECT_FALSE(contains(result.out, "Checking that files")) << result.out;
  EXPECT_TRUE(fs::exists(sandbox.root() / "Sorted" / "report.pdf"));
}

TEST(Readiness, DryRunInATerminalSaysItIsWaitingBeforeTheCheck) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kEverythingRules);
  sandbox.set_settle_seconds(1);
  touch(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run_with_answers({"run", "--dry-run"}, "");

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_EQ(result.err, kWaitLine);
  EXPECT_TRUE(contains(result.out, "report.pdf -> ~/Sorted/report.pdf")) << result.out;
}

TEST(Readiness, NoWaitLineWhenNoFileNeedsTheCheck) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kEverythingRules);
  sandbox.set_settle_seconds(1);
  touch(sandbox.downloads() / "movie.mp4.crdownload");  // left alone by its name, so nothing waits

  auto result = sandbox.run_with_answers({"run", "--dry-run"}, "");

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_FALSE(contains(result.err, "Checking that files")) << result.err;
}

TEST(Readiness, NoWaitLineOutsideATerminal) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kEverythingRules);
  sandbox.set_settle_seconds(1);
  touch(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_FALSE(contains(result.err, "Checking that files")) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf -> ~/Sorted/report.pdf")) << result.out;
}

TEST(Readiness, TimersRunNeverSaysItIsWaiting) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kEverythingRules);
  sandbox.set_settle_seconds(1);
  touch(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run_with_answers({"run", "--scheduled"}, "");

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_FALSE(contains(result.err, "Checking that files")) << result.err;
  EXPECT_TRUE(fs::exists(sandbox.root() / "Sorted" / "report.pdf"));
}

TEST(Readiness, StartSaysItIsWaitingToo) {
  // A new user's first command: its dry-run summary waits on the check too.
  harness::Sandbox sandbox;
  sandbox.write_rules(kEverythingRules);
  sandbox.set_settle_seconds(1);
  touch(sandbox.downloads() / "report.pdf");

  auto start = sandbox.run_with_answers({"start"}, "n\n");

  EXPECT_EQ(start.exit_status, 0) << start.err;
  EXPECT_TRUE(contains(start.err, kWaitLine)) << start.err;
  EXPECT_FALSE(contains(start.out, "Checking that files")) << start.out;
}

TEST(Readiness, WhySaysItIsWaitingToo) {
  harness::Sandbox sandbox;  // no setup, so no Backlog holds the file back from the check
  sandbox.write_rules(kEverythingRules);
  sandbox.set_settle_seconds(1);
  touch(sandbox.downloads() / "report.pdf");

  auto why = sandbox.run_with_answers({"why", "report.pdf"}, "");

  EXPECT_TRUE(contains(why.err, kWaitLine)) << why.err;
  EXPECT_FALSE(contains(why.out, "Checking that files")) << why.out;
}
