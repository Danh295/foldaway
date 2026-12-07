// The hooks module: every FOLDAWAY_TEST_* value is read once, in a build with test hooks (the tests' build), and the
// command Filesystem is chosen from what was read.
#include <gtest/gtest.h>

#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "hooks.hpp"

namespace {
using foldaway::Hooks;
using foldaway::read_hooks;
namespace fs = std::filesystem;

const std::vector<std::string> kVariables{
    "FOLDAWAY_TEST_SETTLE_SECONDS",     "FOLDAWAY_TEST_ASSUME_TERMINAL",    "FOLDAWAY_TEST_NOTIFY_FILE",
    "FOLDAWAY_TEST_LAUNCHCTL",          "FOLDAWAY_TEST_STOP_BEFORE_RENAME", "FOLDAWAY_TEST_STOP_AFTER_RENAME",
    "FOLDAWAY_TEST_ALTER_BEFORE_RENAME", "FOLDAWAY_TEST_DENY_FOLDER"};

// Each test starts with none of the hook variables set, and puts back whatever was set before it.
class HooksTest : public ::testing::Test {
 protected:
  void SetUp() override {
    for (const std::string& name : kVariables) {
      const char* value = std::getenv(name.c_str());
      saved_[name] = value ? std::optional<std::string>(value) : std::nullopt;
      ::unsetenv(name.c_str());
    }
  }
  void TearDown() override {
    for (const auto& [name, value] : saved_) {
      if (value) {
        ::setenv(name.c_str(), value->c_str(), 1);
      } else {
        ::unsetenv(name.c_str());
      }
    }
  }
  static void set(const char* name, const char* value) { ::setenv(name, value, 1); }

 private:
  std::map<std::string, std::optional<std::string>> saved_;
};

TEST_F(HooksTest, NothingSetMeansNoHooks) {
  const Hooks hooks = read_hooks();
  EXPECT_FALSE(hooks.settle_wait);
  EXPECT_FALSE(hooks.assume_terminal);
  EXPECT_FALSE(hooks.notify_file);
  EXPECT_FALSE(hooks.launchctl);
  EXPECT_FALSE(hooks.fault.stop_before_rename);
  EXPECT_FALSE(hooks.fault.stop_after_rename);
  EXPECT_FALSE(hooks.fault.alter_before_rename);
  EXPECT_FALSE(hooks.fault.denied_folder);
}

TEST_F(HooksTest, ReadsEachValue) {
  set("FOLDAWAY_TEST_SETTLE_SECONDS", "0");
  set("FOLDAWAY_TEST_ASSUME_TERMINAL", "1");
  set("FOLDAWAY_TEST_NOTIFY_FILE", "/tmp/notes");
  set("FOLDAWAY_TEST_LAUNCHCTL", "/tmp/fake-launchctl");
  set("FOLDAWAY_TEST_STOP_BEFORE_RENAME", "2");
  set("FOLDAWAY_TEST_STOP_AFTER_RENAME", "3");
  set("FOLDAWAY_TEST_ALTER_BEFORE_RENAME", "1");
  set("FOLDAWAY_TEST_DENY_FOLDER", "/tmp/denied");
  const Hooks hooks = read_hooks();
  EXPECT_EQ(hooks.settle_wait, std::chrono::seconds(0));
  EXPECT_TRUE(hooks.assume_terminal);
  EXPECT_EQ(hooks.notify_file, fs::path("/tmp/notes"));
  EXPECT_EQ(hooks.launchctl, "/tmp/fake-launchctl");
  EXPECT_EQ(hooks.fault.stop_before_rename, 2);
  EXPECT_EQ(hooks.fault.stop_after_rename, 3);
  EXPECT_EQ(hooks.fault.alter_before_rename, 1);
  EXPECT_EQ(hooks.fault.denied_folder, fs::path("/tmp/denied"));
}

TEST_F(HooksTest, IgnoresValuesThatAreNotUnderstood) {
  set("FOLDAWAY_TEST_SETTLE_SECONDS", "61");  // more than a minute
  set("FOLDAWAY_TEST_ASSUME_TERMINAL", "yes");
  set("FOLDAWAY_TEST_NOTIFY_FILE", "");
  set("FOLDAWAY_TEST_LAUNCHCTL", "");
  set("FOLDAWAY_TEST_STOP_BEFORE_RENAME", "0");  // attempts count from 1
  set("FOLDAWAY_TEST_STOP_AFTER_RENAME", "2x");
  set("FOLDAWAY_TEST_DENY_FOLDER", "");
  const Hooks hooks = read_hooks();
  EXPECT_FALSE(hooks.settle_wait);
  EXPECT_FALSE(hooks.assume_terminal);
  EXPECT_FALSE(hooks.notify_file);
  EXPECT_FALSE(hooks.launchctl);
  EXPECT_FALSE(hooks.fault.stop_before_rename);
  EXPECT_FALSE(hooks.fault.stop_after_rename);
  EXPECT_FALSE(hooks.fault.denied_folder);

  set("FOLDAWAY_TEST_SETTLE_SECONDS", "");
  EXPECT_FALSE(read_hooks().settle_wait);
  set("FOLDAWAY_TEST_SETTLE_SECONDS", "-1");
  EXPECT_FALSE(read_hooks().settle_wait);
}

// Read once: a value set after the read changes nothing already handed out.
TEST_F(HooksTest, ValuesAreFixedWhenRead) {
  set("FOLDAWAY_TEST_SETTLE_SECONDS", "5");
  const Hooks hooks = read_hooks();
  set("FOLDAWAY_TEST_SETTLE_SECONDS", "7");
  EXPECT_EQ(hooks.settle_wait, std::chrono::seconds(5));
}

TEST_F(HooksTest, CommandFilesystemFollowsTheFaultSettings) {
  const fs::path folder = fs::temp_directory_path() / ("foldaway-hooks-" + std::to_string(::getpid()));
  fs::create_directories(folder);
  Hooks hooks;
  EXPECT_FALSE(foldaway::command_filesystem(hooks)->list_folder(folder).error);
  hooks.fault.denied_folder = folder;
  EXPECT_EQ(foldaway::command_filesystem(hooks)->list_folder(folder).error,
            std::error_code(EPERM, std::generic_category()));
  fs::remove_all(folder);
}

}  // namespace
