#pragma once
#include <memory>

#include "filesystem.hpp"

namespace foldaway {

// The Filesystem a command that changes files works through. In a shipped build it is always the real disk. Only in
// a build with test hooks (the CMake option FOLDAWAY_TEST_HOOKS, chosen at compile time and never in an optimised
// build) is it a fault-injecting wrapper around the real disk, steered by environment variables so the tests can
// stop the program at a chosen moment and restart it (ticket 10). Rename attempts are counted from 1:
//   FOLDAWAY_TEST_STOP_BEFORE_RENAME=N   the program is killed just before the Nth rename attempt
//   FOLDAWAY_TEST_STOP_AFTER_RENAME=N    the program is killed just after the Nth rename attempt
//   FOLDAWAY_TEST_ALTER_BEFORE_RENAME=N  "!" is appended to the file just before the Nth rename attempt (before a
//                                        stop at the same attempt)
//   FOLDAWAY_TEST_DENY_FOLDER=PATH       listing exactly this folder fails with EPERM, as for a missing macOS grant
// A shipped build never reads these variables.
std::unique_ptr<Filesystem> command_filesystem();

}  // namespace foldaway
