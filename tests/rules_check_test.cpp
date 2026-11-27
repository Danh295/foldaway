#include <gtest/gtest.h>

#include <pwd.h>
#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <tuple>
#include <vector>

#include "harness.hpp"

namespace {
std::string slurp(const std::filesystem::path& p) {
  std::ifstream in(p, std::ios::binary);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}
bool contains(const std::string& hay, const std::string& needle) { return hay.find(needle) != std::string::npos; }
}  // namespace

TEST(RulesCheck, CreatesDefaultRulesFileInSandboxHomeWhenMissing) {
  harness::Sandbox sandbox;

  auto result = sandbox.run({"rules", "check"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(std::filesystem::is_regular_file(sandbox.rules_path()));
  EXPECT_TRUE(contains(result.out, sandbox.rules_path().string())) << result.out;
  EXPECT_TRUE(contains(result.out, "Created")) << result.out;
  EXPECT_TRUE(contains(result.out, "Source folder")) << result.out;
  EXPECT_EQ(result.err, "");

  // The default file is itself valid, and a second check does not recreate it.
  auto again = sandbox.run({"rules", "check"});
  EXPECT_EQ(again.exit_status, 0) << again.err;
  EXPECT_FALSE(contains(again.out, "Created")) << again.out;
}

TEST(RulesCheck, ExistingInvalidFileIsReportedAndLeftUntouched) {
  harness::Sandbox sandbox;
  const std::string bad = "[[rule]]\nname = \"Broken\"\n";  // no destination
  sandbox.write_rules(bad);

  auto result = sandbox.run({"rules", "check"});

  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(contains(result.err, "Broken")) << result.err;
  EXPECT_EQ(slurp(sandbox.rules_path()), bad);
  EXPECT_FALSE(contains(result.out, "Created")) << result.out;
}

TEST(RulesCheck, ValidFileReportsRuleCountAndSourceFolders) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(
sources = ["~/Downloads", "/Volumes/Data/Inbox"]
idle_hours = 48
[[rule]]
name = "Installers"
destination = "~/Downloads/Installers"
extensions = ["DMG", "pkg"]
name_glob = "*setup*"
min_size_bytes = 1
max_size_bytes = 2000
idle_hours = 168
[[rule]]
name = "Rest"
destination = "/Users/someone/Misc"
)");

  auto result = sandbox.run({"rules", "check"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "2 Rules")) << result.out;
  EXPECT_TRUE(contains(result.out, "Source folder: " + sandbox.downloads().string())) << result.out;
  EXPECT_TRUE(contains(result.out, "Source folder: /Volumes/Data/Inbox")) << result.out;
  EXPECT_FALSE(contains(result.out, "Created")) << result.out;
}

TEST(RulesCheck, SourceFoldersDefaultToDownloadsWhenOmitted) {
  harness::Sandbox sandbox;
  sandbox.write_rules("[[rule]]\nname = \"A\"\ndestination = \"~/A\"\n");

  auto result = sandbox.run({"rules", "check"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_TRUE(contains(result.out, "Source folder: " + sandbox.downloads().string())) << result.out;
}

namespace {
struct BadFile {
  const char* label;
  std::string text;
  std::string expected;  // must appear in stderr
};
}  // namespace

TEST(RulesCheck, EachMistakeIsReportedWithRuleNameAndLine) {
  const std::vector<BadFile> cases = {
      {"unknown rule field",
       "[[rule]]\nname = \"Docs\"\ndestination = \"~/D\"\nextension = [\"pdf\"]\n",
       ":4: Rule \"Docs\": unknown field \"extension\""},
      {"unknown top-level field",
       "source = [\"~/Downloads\"]\n[[rule]]\nname = \"A\"\ndestination = \"~/A\"\n",
       ":1: unknown field \"source\""},
      {"misspelled section",
       "[[rules]]\nname = \"A\"\ndestination = \"~/A\"\n", ":1: unknown field \"rules\""},
      {"duplicate name",
       "[[rule]]\nname = \"A\"\ndestination = \"~/A\"\n[[rule]]\nname = \"A\"\ndestination = \"~/B\"\n",
       ":5: Rule \"A\": duplicate Rule name (already used by the Rule at line 1)"},
      {"missing destination", "\n[[rule]]\nname = \"Lost\"\n", ":2: Rule \"Lost\": this Rule has no destination"},
      {"missing name", "[[rule]]\ndestination = \"~/A\"\n", ":1: this Rule has no name"},
      {"relative destination", "[[rule]]\nname = \"R\"\ndestination = \"Documents/x\"\n",
       ":3: Rule \"R\": the destination \"Documents/x\" must be an absolute path or start with \"~/\""},
      {"dot-dot destination", "[[rule]]\nname = \"Up\"\ndestination = \"~/a/../../b\"\n",
       ":3: Rule \"Up\": the destination \"~/a/../../b\" must not contain \"..\""},
      {"toml syntax error", "[[rule]\nname = \"A\"\n", "not valid TOML"},
      {"idle time as text", "[[rule]]\nname = \"T\"\ndestination = \"~/A\"\nidle_hours = \"30\"\n",
       ":4: Rule \"T\": \"idle_hours\" must be a whole number"},
      {"idle time as decimal", "[[rule]]\nname = \"T\"\ndestination = \"~/A\"\nidle_hours = 30.0\n",
       ":4: Rule \"T\": \"idle_hours\" must be a whole number"},
      {"top-level idle time as text", "idle_hours = \"24\"\n[[rule]]\nname = \"A\"\ndestination = \"~/A\"\n",
       ":1: \"idle_hours\" must be a whole number"},
      {"negative idle time", "[[rule]]\nname = \"T\"\ndestination = \"~/A\"\nidle_hours = -1\n",
       ":4: Rule \"T\": \"idle_hours\" must not be negative"},
      {"negative size", "[[rule]]\nname = \"T\"\ndestination = \"~/A\"\nmin_size_bytes = -1\n",
       "\"min_size_bytes\" must not be negative"},
      {"min above max",
       "[[rule]]\nname = \"T\"\ndestination = \"~/A\"\nmin_size_bytes = 9\nmax_size_bytes = 3\n",
       ":4: Rule \"T\": \"min_size_bytes\" is bigger than \"max_size_bytes\""},
      {"dotted extension", "[[rule]]\nname = \"T\"\ndestination = \"~/A\"\nextensions = [\".pdf\"]\n",
       ":4: Rule \"T\": extension \".pdf\" must be written without the leading dot"},
      {"relative Source folder", "sources = [\"Downloads\"]\n",
       ":1: Source folder \"Downloads\" must be an absolute path or start with \"~/\""},
      {"empty Source folder list", "sources = []\n", "must name at least one Source folder"},
  };
  for (const auto& c : cases) {
    harness::Sandbox sandbox;
    sandbox.write_rules(c.text);

    auto result = sandbox.run({"rules", "check"});

    EXPECT_NE(result.exit_status, 0) << c.label;
    EXPECT_TRUE(contains(result.err, c.expected)) << c.label << ": wanted [" << c.expected << "] in:\n" << result.err;
    EXPECT_TRUE(contains(result.err, sandbox.rules_path().string())) << c.label << "\n" << result.err;
    EXPECT_EQ(slurp(sandbox.rules_path()), c.text) << c.label << ": the rules file must not be changed";
  }
}

TEST(RulesCheck, ReportsEveryMistakeInOneFile) {
  harness::Sandbox sandbox;
  sandbox.write_rules(
      "[[rule]]\nname = \"A\"\ndestination = \"x\"\n"
      "[[rule]]\nname = \"B\"\n"
      "[[rule]]\nname = \"B\"\ndestination = \"~/../z\"\n");

  auto result = sandbox.run({"rules", "check"});

  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(contains(result.err, "Rule \"A\"")) << result.err;
  EXPECT_TRUE(contains(result.err, "this Rule has no destination")) << result.err;
  EXPECT_TRUE(contains(result.err, "duplicate Rule name")) << result.err;
  EXPECT_TRUE(contains(result.err, "4 problems")) << result.err;
}

TEST(RulesCheck, ADestinationThatIsAlsoASourceFolderIsAnError) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(sources = ["~/Downloads", "~/Downloads/PDFs/"]
[[rule]]
name = "PDFs"
destination = "~/Downloads/PDFs"
extensions = ["pdf"]
)");

  auto result = sandbox.run({"rules", "check"});

  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(contains(result.err, ":4: Rule \"PDFs\": ")) << result.err;
  EXPECT_TRUE(contains(result.err, "is also a Source folder (~/Downloads/PDFs/)")) << result.err;
}

TEST(RulesCheck, ADestinationThatIsASourceFolderInOtherLetterCaseIsAnError) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(sources = ["~/Downloads", "~/Desktop"]
[[rule]]
name = "PDFs"
destination = "~/desktop"
extensions = ["pdf"]
)");

  auto result = sandbox.run({"rules", "check"});

  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(contains(result.err, ":4: Rule \"PDFs\": ")) << result.err;
  EXPECT_TRUE(contains(result.err, "the destination \"~/desktop\" is also a Source folder (~/Desktop)")) << result.err;
}

TEST(RulesCheck, ADestinationInsideASourceFolderIsFine) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"(sources = ["~/Downloads"]
[[rule]]
name = "PDFs"
destination = "~/Downloads/PDFs"
)");

  auto result = sandbox.run({"rules", "check"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
}

TEST(RulesCheck, RulesWithoutASubcommandFails) {
  harness::Sandbox sandbox;

  auto result = sandbox.run({"rules"});

  EXPECT_NE(result.exit_status, 0);
  EXPECT_FALSE(std::filesystem::exists(sandbox.rules_path()));
}

TEST(RulesCheck, NeverTouchesTheRealHomeFolder) {
  // The sandbox points HOME at itself. The real home is found from the account database, which ignores HOME.
  const passwd* pw = getpwuid(getuid());
  ASSERT_NE(pw, nullptr);
  const std::filesystem::path real_config = std::filesystem::path(pw->pw_dir) / ".config" / "foldaway";
  auto snapshot = [&] {
    std::error_code ec;
    bool exists = std::filesystem::exists(real_config, ec);
    std::filesystem::file_time_type dir_time{}, file_time{};
    if (exists) dir_time = std::filesystem::last_write_time(real_config, ec);
    if (std::filesystem::exists(real_config / "rules.toml", ec))
      file_time = std::filesystem::last_write_time(real_config / "rules.toml", ec);
    return std::make_tuple(exists, dir_time, file_time);
  };
  harness::Sandbox sandbox;
  ASSERT_NE(sandbox.home(), std::filesystem::path(pw->pw_dir));
  const auto before = snapshot();

  auto result = sandbox.run({"rules", "check"});

  EXPECT_EQ(result.exit_status, 0) << result.err;
  EXPECT_EQ(snapshot(), before);
  // The strong half: the program says it worked inside the sandbox, and wrote there.
  EXPECT_TRUE(contains(result.out, sandbox.rules_path().string())) << result.out;
  EXPECT_TRUE(std::filesystem::is_regular_file(sandbox.rules_path()));
}

TEST(RulesCheck, RejectsADestinationAtOrBelowFoldawaysOwnDataFolder) {
  harness::Sandbox sandbox;
  sandbox.write_rules(R"([[rule]]
name = "Inside"
destination = "~/Library/Application Support/foldaway/inbox"
extensions = ["pdf"]

[[rule]]
name = "Itself"
destination = "~/Library/Application Support/Foldaway"
extensions = ["txt"]
)");

  auto result = sandbox.run({"rules", "check"});

  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(contains(result.err, ":3: Rule \"Inside\": the destination \"~/Library/Application Support/foldaway/inbox\" "
                                   "is in foldaway's own data folder"))
      << result.err;
  EXPECT_TRUE(contains(result.err, ":8: Rule \"Itself\": ")) << result.err;
  EXPECT_TRUE(contains(result.err, "2 problems found")) << result.err;
}

TEST(RulesCheck, RejectsADestinationThatReachesTheDataFolderThroughALink) {
  harness::Sandbox sandbox;
  const auto data = sandbox.root() / "Library" / "Application Support" / "Foldaway";
  std::filesystem::create_directories(data);
  std::filesystem::create_directory_symlink(data, sandbox.root() / "Shortcut");
  sandbox.write_rules(R"([[rule]]
name = "Linked"
destination = "~/Shortcut"
extensions = ["pdf"]
)");

  auto result = sandbox.run({"rules", "check"});

  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(contains(result.err, ":3: Rule \"Linked\": the destination \"~/Shortcut\" is in foldaway's own data folder"))
      << result.err;
}

TEST(RulesCheck, RejectsADestinationThatReachesASubfolderOfTheDataFolderThroughALink) {
  harness::Sandbox sandbox;
  const auto nested = sandbox.root() / "Library" / "Application Support" / "Foldaway" / "nested";
  std::filesystem::create_directories(nested);
  std::filesystem::create_directory_symlink(nested, sandbox.root() / "Alias");
  sandbox.write_rules(R"([[rule]]
name = "Linked"
destination = "~/Alias/deeper"
extensions = ["pdf"]
)");

  auto result = sandbox.run({"rules", "check"});

  EXPECT_NE(result.exit_status, 0);
  EXPECT_TRUE(contains(result.err, ":3: Rule \"Linked\": ")) << result.err;
}
