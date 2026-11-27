#include <gtest/gtest.h>

#include <sys/stat.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>

#include "harness.hpp"

namespace {
namespace fs = std::filesystem;

bool contains(const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; }

// Makes a file that arrived and last changed 30 days ago, so it is idle under any idle time a test sets.
void touch(const fs::path& p, const std::string& text = "x") {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << text;
  const auto long_ago = std::chrono::system_clock::now() - std::chrono::hours(24 * 30);
  harness::set_file_dates(p, long_ago, long_ago);
}

// Makes a file that arrived just now.
void touch_new(const fs::path& p, const std::string& text = "x") {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << text;
}

// Every path under root with its kind, size and modified time, to show that nothing changed.
std::map<std::string, std::string> snapshot(const fs::path& root) {
  std::map<std::string, std::string> out;
  for (const auto& entry : fs::recursive_directory_iterator(root)) {
    struct stat info {};
    lstat(entry.path().c_str(), &info);
    out[entry.path().string()] = std::to_string(info.st_mode) + " " + std::to_string(info.st_size) + " " +
                                 std::to_string(info.st_mtimespec.tv_sec) + "." +
                                 std::to_string(info.st_mtimespec.tv_nsec);
  }
  return out;
}

const char* kPdfRules = R"(
[[rule]]
name = "PDFs"
destination = "~/Downloads/PDFs"
extensions = ["pdf"]
)";

}  // namespace

TEST(DryRun, ShowsMatchingRuleAndPredictedDestination) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf -> ~/Downloads/PDFs/report.pdf (Rule \"PDFs\")")) << result.out;
}

TEST(DryRun, NameClashShowsTheCounterCandidate) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");
  touch(sandbox.downloads() / "PDFs" / "report.pdf");
  touch(sandbox.downloads() / "PDFs" / "report (2).pdf");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf -> ~/Downloads/PDFs/report (3).pdf (Rule \"PDFs\")")) << result.out;
}

TEST(DryRun, NameClashIgnoresLetterCaseOnACaseInsensitiveDisk) {
  harness::Sandbox sandbox;
  touch(sandbox.root() / "probe");
  if (!fs::exists(sandbox.root() / "PROBE")) GTEST_SKIP() << "the temporary folder's disk is case-sensitive";
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");
  touch(sandbox.downloads() / "PDFs" / "Report.PDF");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf -> ~/Downloads/PDFs/report (2).pdf (Rule \"PDFs\")")) << result.out;
}

TEST(DryRun, TwoFilesHeadingForTheSameNameGetDifferentCandidates) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(
sources = ["~/Downloads", "~/Desktop"]
[[rule]]
name = "PDFs"
destination = "~/PDFs"
extensions = ["pdf"]
)");
  touch(sandbox.downloads() / "report.pdf");
  touch(sandbox.root() / "Desktop" / "report.pdf");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf -> ~/PDFs/report.pdf (Rule \"PDFs\")")) << result.out;
  EXPECT_TRUE(contains(result.out, "report.pdf -> ~/PDFs/report (2).pdf (Rule \"PDFs\")")) << result.out;
}

TEST(DryRun, DestinationOnADifferentDiskIsSkipped) {
  harness::Sandbox sandbox;
  // /dev is its own small file system on every Mac, so a destination under it is on a different disk from the
  // temporary folder. Nothing is created there: a dry run never touches a destination.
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

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf: left alone, different disk (Rule \"Elsewhere\")")) << result.out;
}

TEST(DryRun, DestinationOnADriveThatIsNotPluggedInIsADifferentDisk) {
  harness::Sandbox sandbox;
  ASSERT_FALSE(fs::exists("/Volumes/foldaway-test-not-mounted"));
  sandbox.write_rules(R"(
[[rule]]
name = "Backup"
destination = "/Volumes/foldaway-test-not-mounted/PDFs"
extensions = ["pdf"]
)");
  touch(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf: left alone, different disk (Rule \"Backup\")")) << result.out;
}

TEST(DryRun, DestinationThroughABrokenLinkIsADifferentDisk) {
  harness::Sandbox sandbox;
  fs::create_directory_symlink("/Volumes/foldaway-test-not-mounted/Archive", sandbox.root() / "Archive");
  sandbox.write_rules(R"(
[[rule]]
name = "Archive"
destination = "~/Archive"
extensions = ["pdf"]
)");
  touch(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf: left alone, different disk (Rule \"Archive\")")) << result.out;
}

TEST(DryRun, ChangesNothingOnDiskAndWritesNoDatabase) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");
  touch(sandbox.downloads() / "notes.txt");
  const auto before = snapshot(sandbox.root());

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf -> ~/Downloads/PDFs/report.pdf")) << result.out;
  EXPECT_EQ(snapshot(sandbox.root()), before);
  EXPECT_FALSE(fs::exists(sandbox.downloads() / "PDFs"));
  EXPECT_FALSE(fs::exists(sandbox.database_path().parent_path()));
  EXPECT_FALSE(fs::exists(sandbox.root() / "Library"));
}

TEST(DryRun, WithNoRulesFileUsesTheDefaultRulesAndCreatesNothing) {
  harness::Sandbox sandbox;  // no rules file written
  touch(sandbox.downloads() / "a.pdf");
  const auto before = snapshot(sandbox.root());

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "a.pdf -> ~/Downloads/PDFs/a.pdf (Rule \"PDFs\")")) << result.out;
  EXPECT_TRUE(contains(result.err, "foldaway rules check")) << result.err;
  EXPECT_EQ(snapshot(sandbox.root()), before);
  EXPECT_FALSE(fs::exists(sandbox.rules_path()));
}

TEST(DryRun, BrokenLinkAsTheRulesFileIsAnErrorNotTheDefaultRules) {
  harness::Sandbox sandbox;
  fs::create_directories(sandbox.rules_path().parent_path());
  fs::create_symlink(sandbox.root() / "gone.toml", sandbox.rules_path());

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_NE(result.exit_status, 0);
  EXPECT_FALSE(contains(result.out, "using the default Rules")) << result.out;
  EXPECT_TRUE(contains(result.err, "rules file")) << result.err;
}

TEST(Unsorted, WithNoRulesFileUsesTheDefaultRulesAndCreatesNothing) {
  harness::Sandbox sandbox;
  touch(sandbox.downloads() / "notes.txt");
  const auto before = snapshot(sandbox.root());

  auto result = sandbox.run({"unsorted"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "~/Downloads/notes.txt\n")) << result.out;
  EXPECT_EQ(snapshot(sandbox.root()), before);
  EXPECT_FALSE(fs::exists(sandbox.rules_path()));
}

TEST(DryRun, FinderFilesAreExcluded) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(
[[rule]]
name = "Everything"
destination = "~/Sorted"
name_glob = "*"
)");
  touch(sandbox.downloads() / ".DS_Store");
  touch(sandbox.downloads() / ".localized");
  touch(sandbox.downloads() / "Icon\r");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, ".DS_Store: left alone, excluded")) << result.out;
  EXPECT_TRUE(contains(result.out, ".localized: left alone, excluded")) << result.out;
  // Printed with its carriage return escaped (ticket 09), so it cannot break the line.
  EXPECT_TRUE(contains(result.out, "Icon\\r: left alone, excluded")) << result.out;
  EXPECT_TRUE(contains(result.out, "0 files would move; 3 items left alone.")) << result.out;
}

TEST(DryRun, DestinationThatIsAFileIsNotAFolder) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "PDFs");  // a file where the destination folder should be
  touch(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf: left alone, destination is not a folder (Rule \"PDFs\")"))
      << result.out;
}

TEST(DryRun, DestinationBelowAFileIsNotAFolder) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(
[[rule]]
name = "Deep"
destination = "~/Blocked/Sub"
extensions = ["pdf"]
)");
  touch(sandbox.root() / "Blocked");
  touch(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf: left alone, destination is not a folder (Rule \"Deep\")"))
      << result.out;
}

TEST(DryRun, FileAlreadyInItsRulesDestinationIsLeftAlone) {
  harness::Sandbox sandbox;
  // Written as the Source folder's own path this is a `rules check` error; reached through a link it is the same
  // folder by another name, which only the Planner can see.
  fs::create_directory_symlink(sandbox.downloads(), sandbox.root() / "DownloadsAlias");
  sandbox.write_rules(R"(
[[rule]]
name = "Keep"
destination = "~/DownloadsAlias"
extensions = ["pdf"]
)");
  touch(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf: left alone, already in its destination folder (Rule \"Keep\")"))
      << result.out;
  EXPECT_FALSE(contains(result.out, "(2)")) << result.out;
}

TEST(DryRun, EachSourceFolderIsNamedAboveItsFiles) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(
sources = ["~/Downloads", "~/Desktop"]
[[rule]]
name = "PDFs"
destination = "~/PDFs"
extensions = ["pdf"]
)");
  touch(sandbox.downloads() / "a.pdf");
  touch(sandbox.root() / "Desktop" / "b.pdf");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  const auto downloads = result.out.find("Source folder ~/Downloads\n");
  const auto a = result.out.find("a.pdf");
  const auto desktop = result.out.find("Source folder ~/Desktop\n");
  const auto b = result.out.find("b.pdf");
  ASSERT_NE(downloads, std::string::npos) << result.out;
  ASSERT_NE(desktop, std::string::npos) << result.out;
  EXPECT_LT(downloads, a);
  EXPECT_LT(a, desktop);
  EXPECT_LT(desktop, b);
}

TEST(DryRun, UnreadableOrMissingSourceFolderIsReported) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(
sources = ["~/Downloads", "~/Missing"]
)" + std::string(kPdfRules));
  touch(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(contains(result.out, "report.pdf -> ~/Downloads/PDFs/report.pdf")) << result.out;
  EXPECT_TRUE(contains(result.err, "Source folder ~/Missing cannot be read")) << result.err;
}

TEST(DryRun, ASourceFolderNamedTwiceIsScannedOnce) {
  harness::Sandbox sandbox;
  fs::create_directory_symlink(sandbox.downloads(), sandbox.root() / "Alias");
  sandbox.write_rules(R"(
sources = ["~/Downloads", "~/Alias", "~/Downloads/"]
)" + std::string(kPdfRules));
  touch(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "1 file would move; 0 items left alone.")) << result.out;
}

TEST(DryRun, TwoRulesReachingOneFolderByDifferentPathsDoNotShareAName) {
  harness::Sandbox sandbox;
  fs::create_directories(sandbox.root() / "Sorted");
  fs::create_directory_symlink(sandbox.root() / "Sorted", sandbox.root() / "SortedAlias");
  // Two files called report.pdf, sent by size to the same folder under two spellings.
  sandbox.write_rules(R"(
sources = ["~/Downloads", "~/Desktop"]
[[rule]]
name = "Small"
destination = "~/Sorted"
max_size_bytes = 1
[[rule]]
name = "Big"
destination = "~/SortedAlias"
)");
  touch(sandbox.downloads() / "report.pdf", "x");
  touch(sandbox.root() / "Desktop" / "report.pdf", "bigger");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf -> ~/Sorted/report.pdf (Rule \"Small\")")) << result.out;
  EXPECT_TRUE(contains(result.out, "report.pdf -> ~/SortedAlias/report (2).pdf (Rule \"Big\")")) << result.out;
}

TEST(DryRun, NewFolderReachedThroughALinkedParentSharesNames) {
  harness::Sandbox sandbox;
  fs::create_directories(sandbox.root() / "Sorted");
  fs::create_directory_symlink(sandbox.root() / "Sorted", sandbox.root() / "Alias");
  sandbox.write_rules(R"(
sources = ["~/Downloads", "~/Desktop"]
[[rule]]
name = "Small"
destination = "~/Sorted/New"
max_size_bytes = 1
[[rule]]
name = "Big"
destination = "~/Alias/New"
)");
  touch(sandbox.downloads() / "report.pdf", "x");
  touch(sandbox.root() / "Desktop" / "report.pdf", "bigger");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf -> ~/Sorted/New/report.pdf (Rule \"Small\")")) << result.out;
  EXPECT_TRUE(contains(result.out, "report.pdf -> ~/Alias/New/report (2).pdf (Rule \"Big\")")) << result.out;
}

TEST(DryRun, NamesThatDifferOnlyInAccentedLetterCaseClash) {
  harness::Sandbox sandbox;
  touch(sandbox.root() / "probe");
  if (!fs::exists(sandbox.root() / "PROBE")) GTEST_SKIP() << "the temporary folder's disk is case-sensitive";
  sandbox.write_rules(R"(
sources = ["~/Downloads", "~/Desktop"]
[[rule]]
name = "PDFs"
destination = "~/PDFs"
extensions = ["pdf"]
)");
  touch(sandbox.downloads() / "\xC3\x89t\xC3\xA9.pdf");          // "Été.pdf", accents as single letters
  touch(sandbox.root() / "Desktop" / "e\xCC\x81t\xC3\xA9.pdf");  // "été.pdf", first accent as a combining mark

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, " (2).pdf (Rule \"PDFs\")")) << result.out;
}

TEST(DryRun, MissingSourceFolderNamedTwiceIsReportedOnce) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(
sources = ["~/Gone", "~/Gone/"]
)" + std::string(kPdfRules));

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_NE(result.exit_status, 0);
  const auto first = result.err.find("~/Gone");
  ASSERT_NE(first, std::string::npos) << result.err;
  EXPECT_EQ(result.err.find("~/Gone", first + 1), std::string::npos) << result.err;
}

TEST(DryRun, SourceFolderWhoseFilesCannotBeLookedAtIsReportedNotTreatedAsEmpty) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");
  // Read permission without search permission: the names can be listed but the files cannot be looked at.
  fs::permissions(sandbox.downloads(), fs::perms::owner_read);

  auto result = sandbox.run({"run", "--dry-run"});

  fs::permissions(sandbox.downloads(), fs::perms::owner_all);
  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(contains(result.err, "Source folder ~/Downloads cannot be read")) << result.err;
}

TEST(Cli, OnlyOneCommandIsRunPerCall) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);

  auto result = sandbox.run({"run", "unsorted"});

  EXPECT_NE(result.exit_status, 0);
  EXPECT_FALSE(contains(result.out, "No Rule matches")) << result.out;
}

TEST(DryRun, FileNoRuleMatchesIsLeftAloneWithReason) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "notes.txt");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "notes.txt: left alone, no matching rule")) << result.out;
  EXPECT_TRUE(contains(result.out, "0 files would move; 1 item left alone.")) << result.out;
}

TEST(DryRun, FoldersLinksAndAppBundlesAreSkippedAsWrongKindOfItem) {
  harness::Sandbox sandbox;
  // A Rule with no conditions matches every name, so only the kind of item keeps these from moving.
  sandbox.write_rules(R"(
[[rule]]
name = "Everything"
destination = "~/Sorted"
)");
  fs::create_directory(sandbox.downloads() / "Projects");
  fs::create_directories(sandbox.downloads() / "Tool.app" / "Contents");
  touch(sandbox.root() / "elsewhere.pdf");
  fs::create_symlink(sandbox.root() / "elsewhere.pdf", sandbox.downloads() / "link.pdf");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "Projects: left alone, wrong kind of item (folder)")) << result.out;
  EXPECT_TRUE(contains(result.out, "Tool.app: left alone, wrong kind of item (app bundle)")) << result.out;
  EXPECT_TRUE(contains(result.out, "link.pdf: left alone, wrong kind of item (symbolic link)")) << result.out;
  EXPECT_TRUE(contains(result.out, "0 files would move; 3 items left alone.")) << result.out;
}

TEST(DryRun, FilesInsideADestinationFolderAreNeverReSorted) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "PDFs" / "already-sorted.pdf");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_FALSE(contains(result.out, "already-sorted.pdf")) << result.out;
  EXPECT_TRUE(contains(result.out, "PDFs: left alone, wrong kind of item (folder)")) << result.out;
}

TEST(Unsorted, ListsTheOneFileNoRuleMatchesAndSaysOneFile) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");
  touch(sandbox.downloads() / "notes.txt");
  fs::create_directory(sandbox.downloads() / "Projects");

  auto result = sandbox.run({"unsorted"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "~/Downloads/notes.txt\n")) << result.out;
  EXPECT_FALSE(contains(result.out, "report.pdf")) << result.out;
  EXPECT_FALSE(contains(result.out, "Projects")) << result.out;
  EXPECT_TRUE(contains(result.out, "No Rule matches 1 file.")) << result.out;
  EXPECT_FALSE(contains(result.out, "1 files")) << result.out;
}

TEST(Unsorted, CountsSeveralFiles) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "a.txt");
  touch(sandbox.downloads() / "b.mov");

  auto result = sandbox.run({"unsorted"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "~/Downloads/a.txt\n~/Downloads/b.mov\n")) << result.out;
  EXPECT_TRUE(contains(result.out, "No Rule matches 2 files.")) << result.out;
}

TEST(Unsorted, FinderFilesAreNotListed) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / ".DS_Store");
  touch(sandbox.downloads() / ".localized");
  touch(sandbox.downloads() / "Icon\r");

  auto result = sandbox.run({"unsorted"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_FALSE(contains(result.out, ".DS_Store")) << result.out;
  EXPECT_FALSE(contains(result.out, ".localized")) << result.out;
  EXPECT_FALSE(contains(result.out, "Icon")) << result.out;
  EXPECT_TRUE(contains(result.out, "No Rule matches 0 files.")) << result.out;
}

TEST(Unsorted, SaysSoWhenEveryFileMatchesARule) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  touch(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run({"unsorted"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "No Rule matches 0 files.")) << result.out;
}

// Idle time.

TEST(DryRun, ACopyThatKeptAnOldModifiedDateWaitsFromWhenItWasAdded) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);  // default idle time: 24 hours
  // As a copy that keeps dates would: it arrives now, but its modified date is a year old.
  const fs::path file = sandbox.downloads() / "report.pdf";
  touch_new(file);
  const auto now = std::chrono::system_clock::now();
  harness::set_file_dates(file, now - std::chrono::hours(24 * 365), now);

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf: left alone, not idle yet (")) << result.out;
  EXPECT_TRUE(contains(result.out, " left, counted from when it was added) (Rule \"PDFs\")")) << result.out;
  EXPECT_FALSE(contains(result.out, "last opened")) << result.out;
  EXPECT_TRUE(contains(result.out, "0 files would move")) << result.out;
}

TEST(DryRun, ARuleWithIdleTimeZeroMovesANewFile) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(
idle_hours = 48
[[rule]]
name = "PDFs"
destination = "~/Downloads/PDFs"
extensions = ["pdf"]
idle_hours = 0
)");
  touch_new(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf -> ~/Downloads/PDFs/report.pdf (Rule \"PDFs\")")) << result.out;
}

TEST(DryRun, AFileWithAModifiedDateInTheFutureIsLeftAloneAndSaysSo) {
  harness::Sandbox sandbox;
  sandbox.write_rules(kPdfRules);
  const fs::path file = sandbox.downloads() / "report.pdf";
  touch_new(file);
  const auto now = std::chrono::system_clock::now();
  harness::set_file_dates(file, now + std::chrono::hours(24 * 365 * 5), now - std::chrono::hours(48));

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out,
                       "report.pdf: left alone, date is in the future (when it was last changed) (Rule \"PDFs\")"))
      << result.out;
  EXPECT_TRUE(contains(result.out, "0 files would move")) << result.out;
}

TEST(DryRun, TheTopLevelIdleTimeAppliesToARuleWithoutItsOwn) {
  harness::Sandbox sandbox;
  sandbox.write_rules("idle_hours = 0\n" + std::string(kPdfRules));
  touch_new(sandbox.downloads() / "report.pdf");

  auto result = sandbox.run({"run", "--dry-run"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "report.pdf -> ~/Downloads/PDFs/report.pdf (Rule \"PDFs\")")) << result.out;
}
