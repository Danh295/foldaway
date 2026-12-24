cmake_minimum_required(VERSION 3.28)
project(foldaway VERSION 0.1.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(FOLDAWAY_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
# Test hooks let the test harness steer the program: shorten the readiness wait through FOLDAWAY_TEST_SETTLE_SECONDS,
# write the notification to the file FOLDAWAY_TEST_NOTIFY_FILE instead of showing a banner, and swap in the
# fault-injecting Filesystem (src/fault_filesystem.hpp) that stops the program at a chosen rename for the crash-point
# tests. They are on for development and test builds and off by default for an optimised build such as Homebrew's
# Release, so the shipped program never reads them. The tests need them. All are read in one place, src/hooks.cpp.
string(TOLOWER "${CMAKE_BUILD_TYPE}" foldaway_build_type)
set(foldaway_optimised_build OFF)
if(foldaway_build_type MATCHES "^(release|relwithdebinfo|minsizerel)$")
  set(foldaway_optimised_build ON)
endif()
if(foldaway_optimised_build)
  set(foldaway_test_hooks_default OFF)
else()
  set(foldaway_test_hooks_default ON)
endif()
option(FOLDAWAY_TEST_HOOKS "Build the test hooks into the program (needed by the tests)" ${foldaway_test_hooks_default})

include(cmake/Dependencies.cmake)

# Sanitizers apply to every target defined below, including tests.
if(FOLDAWAY_SANITIZE)
  # Without -fno-sanitize-recover, UBSan prints an error and keeps going, so a test (and CI) can still pass.
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

configure_file(src/version.hpp.in ${CMAKE_BINARY_DIR}/generated/version.hpp @ONLY)

# Strict warnings for our own code only, never for fetched dependencies.
add_library(foldaway_warnings INTERFACE)
target_compile_options(foldaway_warnings INTERFACE -Wall -Wextra -Wpedantic -Werror)

add_library(foldaway_core STATIC src/cli.cpp src/config.cpp src/paths.cpp src/rule_engine.cpp src/filesystem.cpp src/planner.cpp src/idle.cpp
                          src/database.cpp src/lock.cpp src/mover.cpp
                          src/printable.cpp src/run_safety.cpp
                          src/receipt_text.cpp
                          src/notify.cpp
                          src/mover_undo.cpp src/review_hint.cpp src/planner_purposes.cpp
                          src/mover_recovery.cpp
                          src/local_time.cpp src/service_check.cpp
                          src/mover_fix.cpp src/learned_rules_text.cpp src/rules.cpp
                          src/prompt.cpp src/questions_text.cpp
                          src/text.cpp src/hooks.cpp src/session.cpp src/session_report.cpp
                          src/record.cpp src/looking.cpp src/looking_text.cpp
                          src/record_edits.cpp src/record_edits_text.cpp src/tidying.cpp src/tidying_text.cpp
                          src/tidying_questions.cpp src/tidying_fix.cpp src/tidying_fix_text.cpp)
target_include_directories(foldaway_core PUBLIC src PRIVATE ${CMAKE_BINARY_DIR}/generated)
target_link_libraries(foldaway_core PRIVATE CLI11::CLI11 tomlplusplus::tomlplusplus foldaway_warnings)
# SQLite is reached only from src/database.cpp (the Database module).
target_link_libraries(foldaway_core PRIVATE sqlite3)
# CoreFoundation folds file names the way a Mac disk compares them (letter case and accent spelling).
target_link_libraries(foldaway_core PUBLIC "-framework CoreFoundation")
# CoreServices gives Spotlight's last-opened date, one of the dates that decide whether a file is idle.
target_link_libraries(foldaway_core PUBLIC "-framework CoreServices")
# Never in an optimised configuration (Release, RelWithDebInfo, MinSizeRel, any letter case), whatever the option
# says: the option's value is saved in the build folder the first time, so a folder reconfigured as Release (or a
# multi-config generator such as Xcode, where the configuration is picked at build time) could otherwise keep them.
if(FOLDAWAY_TEST_HOOKS)
  target_compile_definitions(foldaway_core PRIVATE
                             $<$<NOT:$<CONFIG:Release,RelWithDebInfo,MinSizeRel>>:FOLDAWAY_TEST_HOOKS>)
  # The fault-injecting Filesystem is made only by src/hooks.cpp with the hooks on, so it is built only then.
  target_sources(foldaway_core PRIVATE
                 $<$<NOT:$<CONFIG:Release,RelWithDebInfo,MinSizeRel>>:${PROJECT_SOURCE_DIR}/src/fault_filesystem.cpp>)
endif()

# The TUI (ADR 0008): a second adapter over the command groups, beside the CLI. The core never depends on it.
add_library(foldaway_tui STATIC src/tui.cpp src/tui_state.cpp src/tui_screens.cpp src/tui_refresh.cpp)
target_link_libraries(foldaway_tui PUBLIC foldaway_core ftxui::ftxui PRIVATE foldaway_warnings)

add_executable(foldaway src/main.cpp)
target_link_libraries(foldaway PRIVATE foldaway_tui foldaway_warnings)

# Always on, so turning the hooks off rewrites the test list without the tests instead of leaving an old one behind.
enable_testing()
# The tests need the hooks compiled in, which an optimised build type never has, so they are left out there too.
if(FOLDAWAY_TEST_HOOKS AND NOT foldaway_optimised_build)
  add_subdirectory(tests)
elseif(foldaway_optimised_build)
  message(STATUS "Optimised build: no test hooks, so the tests are not built")
else()
  # A warning, not a status line: ctest in such a folder finds no tests and still exits 0.
  message(WARNING "FOLDAWAY_TEST_HOOKS is off, so the tests are not built")
endif()
