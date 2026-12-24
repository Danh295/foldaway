# Every dependency is fetched at an exact, pinned revision. Update a pin on purpose, never by accident.
# A build with no network (Homebrew's) passes FETCHCONTENT_SOURCE_DIR_<NAME> (CLI11, TOMLPLUSPLUS,
# FTXUI, SQLITE_AMALGAMATION) pointing at the same sources unpacked beforehand; see packaging/homebrew/foldaway.rb. When you
# change a pin here, change the matching resource there too (packaging/homebrew/RELEASING.md).
include(FetchContent)
set(FETCHCONTENT_QUIET ON)

# CLI11 v2.7.2 (annotated tag; this is the commit it points at)
FetchContent_Declare(CLI11
  GIT_REPOSITORY https://github.com/CLIUtils/CLI11.git
  GIT_TAG cbd58a3696887b34c70949aef21a71735a0c2ad5)

# toml++ v3.4.0
FetchContent_Declare(tomlplusplus
  SYSTEM
  GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git
  GIT_TAG 30172438cee64926dc41fdd9c11fb3ba5b2ba9de)

# FTXUI v7.0.3 (the TUI's drawing and key reading; only src/tui*.cpp and hpp include it)
FetchContent_Declare(ftxui
  GIT_REPOSITORY https://github.com/ArthurSonzogni/FTXUI.git
  GIT_TAG f921fad208912747c17d129a8ef75ec7624b6eec)

# GoogleTest v1.18.0
FetchContent_Declare(googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG 063de7e9578f82b369302001269680b4b1553359)

# SQLite 3.54.1 amalgamation, pinned by content hash (past the 2026 WAL-reset fix).
FetchContent_Declare(sqlite_amalgamation
  URL https://www.sqlite.org/2026/sqlite-amalgamation-3540100.zip
  URL_HASH SHA256=0a9c8e34352dad46006aa82836d5383bff9dc6bc9ce5a60553c05aa30e6ad1f9)

set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)  # only GoogleTest itself is used
set(CLI11_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CLI11_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CLI11_PRECOMPILED OFF CACHE BOOL "" FORCE)
set(CLI11_INSTALL OFF CACHE BOOL "" FORCE)
set(FTXUI_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(FTXUI_QUIET ON CACHE BOOL "" FORCE)
set(FTXUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(FTXUI_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(FTXUI_BUILD_TESTS OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(CLI11 tomlplusplus ftxui sqlite_amalgamation)
# Lists of elements pass between our code and FTXUI's compiled code. AddressSanitizer marks the unused end of a list, so
# with only one side built for it, it would report errors that are not there. Hence FTXUI gets it too.
if(FOLDAWAY_SANITIZE)
  foreach(library screen dom component)
    target_compile_options(${library} PRIVATE -fsanitize=address -fno-omit-frame-pointer)
  endforeach()
endif()
# GoogleTest only where the tests are built (never in an optimised build such as Homebrew's), so a release build needs
# nothing but the four above.
if(FOLDAWAY_TEST_HOOKS AND NOT foldaway_optimised_build)
  FetchContent_MakeAvailable(googletest)
endif()

# SQLite is compiled from the bundled source so every Mac and CI runner gets the same version and options.
add_library(sqlite3 STATIC ${sqlite_amalgamation_SOURCE_DIR}/sqlite3.c)
target_include_directories(sqlite3 PUBLIC ${sqlite_amalgamation_SOURCE_DIR})
target_compile_definitions(sqlite3 PUBLIC SQLITE_ENABLE_FTS5=1 SQLITE_THREADSAFE=1)
