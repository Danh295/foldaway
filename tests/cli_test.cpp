#include <gtest/gtest.h>

#include <algorithm>
#include <regex>

#include "harness.hpp"

TEST(Cli, VersionFlagPrintsNameAndVersion) {
  harness::Sandbox sandbox;

  auto result = sandbox.run({"--version"});

  EXPECT_EQ(result.exit_status, 0);
  EXPECT_TRUE(std::regex_match(result.out, std::regex(R"(foldaway \d+\.\d+\.\d+\n)"))) << result.out;
  EXPECT_EQ(result.err, "");
}

TEST(Cli, NoArgumentsPrintsHelpAndSucceeds) {
  harness::Sandbox sandbox;

  auto result = sandbox.run({});

  EXPECT_EQ(result.exit_status, 0);
  EXPECT_NE(result.out.find("foldaway"), std::string::npos) << result.out;
  EXPECT_NE(result.out.find("--help"), std::string::npos) << result.out;
  EXPECT_NE(result.out.find("--version"), std::string::npos) << result.out;
  EXPECT_EQ(result.err, "");
}

// The TUI opens only on real terminals: the hook that lets a pipe answer questions does not open it.
// Standard output is a pipe here too; a real terminal there with a piped input is checked by hand (ticket 42).
TEST(Cli, NoArgumentsPrintsHelpWhenATestHookTreatsThePipeAsATerminal) {
  harness::Sandbox sandbox;

  auto result = sandbox.run_with_answers({}, "");

  EXPECT_EQ(result.exit_status, 0);
  EXPECT_EQ(result.out, sandbox.run({"--help"}).out);
  EXPECT_EQ(result.err, "");
}

// The help opens with the README's headline, so the program and the README describe it the same way. The help
// library wraps it to the terminal's usual width, so line breaks are read as spaces.
TEST(Cli, HelpOpensWithTheHeadline) {
  harness::Sandbox sandbox;

  auto result = sandbox.run({"--help"});
  std::string joined = result.out;
  std::replace(joined.begin(), joined.end(), '\n', ' ');

  EXPECT_EQ(result.exit_status, 0);
  EXPECT_TRUE(joined.starts_with("foldaway tidies your Downloads once you're done with them, shows you what it "
                                 "moved, and puts anything back. "))
      << result.out;
  EXPECT_EQ(result.err, "");
}

TEST(Cli, UnknownOptionFailsWithMessageOnStderr) {
  harness::Sandbox sandbox;

  auto result = sandbox.run({"--no-such-option"});

  EXPECT_NE(result.exit_status, 0);
  EXPECT_NE(result.err.find("--no-such-option"), std::string::npos) << result.err;
  EXPECT_EQ(result.out, "");
}

TEST(Harness, SandboxIsFreshEmptyIsolatedAndRemovedAfterwards) {
  std::filesystem::path root;
  {
    harness::Sandbox first;
    harness::Sandbox second;
    root = first.root();

    EXPECT_NE(first.root(), second.root());
    EXPECT_TRUE(std::filesystem::is_directory(first.downloads()));
    EXPECT_TRUE(std::filesystem::is_empty(first.downloads()));
    EXPECT_FALSE(std::filesystem::exists(first.database_path()));

    first.run({"--version"});

    // Running the program inside the sandbox leaves no stray files behind.
    EXPECT_TRUE(std::filesystem::is_empty(first.downloads()));
    EXPECT_EQ(std::distance(std::filesystem::directory_iterator(first.root()), std::filesystem::directory_iterator()), 1);
  }
  EXPECT_FALSE(std::filesystem::exists(root));
}
