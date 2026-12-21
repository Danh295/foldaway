#pragma once
#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

#include "fault_filesystem.hpp"
#include "filesystem.hpp"

namespace foldaway {

// Test hooks let the test harness steer the program. They exist only in a build with test hooks (the CMake option
// FOLDAWAY_TEST_HOOKS, chosen at compile time and never in an optimised build such as Homebrew's Release); there
// read_hooks gives empty Hooks and never reads the environment. This is the one place that reads them: once, at
// start-up, and each value is handed to the module that needs it.
struct Hooks {
  // FOLDAWAY_TEST_SETTLE_SECONDS: a whole number up to 60 that replaces the readiness check's wait, so the harness
  // need not wait seconds on every call. Anything else in it is ignored.
  std::optional<std::chrono::seconds> settle_wait;
  // FOLDAWAY_TEST_ASSUME_TERMINAL=1: standard input and standard error count as a terminal even when they are pipes,
  // so the tests can answer the questions and see the line said before the readiness check's wait.
  bool assume_terminal = false;
  // FOLDAWAY_TEST_NOTIFY_FILE: the file a Run's notification words are added to instead of showing a banner.
  std::optional<std::filesystem::path> notify_file;
  // FOLDAWAY_TEST_LAUNCHCTL: a stand-in for launchctl, so the service on the machine running the tests never changes
  // what `status` says.
  std::optional<std::string> launchctl;
  // The fault-injecting Filesystem's settings (fault_filesystem.hpp), each a whole number from 1 up:
  //   FOLDAWAY_TEST_STOP_BEFORE_RENAME=N, FOLDAWAY_TEST_STOP_AFTER_RENAME=N, FOLDAWAY_TEST_ALTER_BEFORE_RENAME=N;
  // and FOLDAWAY_TEST_DENY_FOLDER=PATH.
  FaultSettings fault;
};

// The hooks in the environment now. Call once, at start-up.
Hooks read_hooks();

// The Filesystem a command that changes files works through. In a shipped build it is always the real disk; in a
// build with test hooks it is the fault-injecting wrapper around the real disk, steered by hooks.fault.
std::unique_ptr<Filesystem> command_filesystem(const Hooks& hooks);

}  // namespace foldaway
