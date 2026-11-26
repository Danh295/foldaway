cmake_minimum_required(VERSION 3.28)
project(foldaway VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(FOLDAWAY_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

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

add_library(foldaway_core STATIC src/cli.cpp src/config.cpp src/paths.cpp src/rule_engine.cpp src/filesystem.cpp src/planner.cpp src/idle.cpp)
target_include_directories(foldaway_core PUBLIC src PRIVATE ${CMAKE_BINARY_DIR}/generated)
target_link_libraries(foldaway_core PRIVATE CLI11::CLI11 tomlplusplus::tomlplusplus foldaway_warnings)
# CoreFoundation folds file names the way a Mac disk compares them (letter case and accent spelling).
target_link_libraries(foldaway_core PUBLIC "-framework CoreFoundation")
# CoreServices gives Spotlight's last-opened date, one of the dates that decide whether a file is idle.
target_link_libraries(foldaway_core PUBLIC "-framework CoreServices")

add_executable(foldaway src/main.cpp)
target_link_libraries(foldaway PRIVATE foldaway_core foldaway_warnings)

enable_testing()
add_subdirectory(tests)
