cmake_minimum_required(VERSION 3.28)
project(tidemark VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(TIDEMARK_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

include(cmake/Dependencies.cmake)

# Sanitizers apply to every target defined below, including tests.
if(TIDEMARK_SANITIZE)
  # Without -fno-sanitize-recover, UBSan prints an error and keeps going, so a test (and CI) can still pass.
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

configure_file(src/version.hpp.in ${CMAKE_BINARY_DIR}/generated/version.hpp @ONLY)

# Strict warnings for our own code only, never for fetched dependencies.
add_library(tidemark_warnings INTERFACE)
target_compile_options(tidemark_warnings INTERFACE -Wall -Wextra -Wpedantic -Werror)

add_library(tidemark_core STATIC src/cli.cpp src/config.cpp src/paths.cpp src/rule_engine.cpp)
target_include_directories(tidemark_core PUBLIC src PRIVATE ${CMAKE_BINARY_DIR}/generated)
target_link_libraries(tidemark_core PRIVATE CLI11::CLI11 tomlplusplus::tomlplusplus tidemark_warnings)

add_executable(tidemark src/main.cpp)
target_link_libraries(tidemark PRIVATE tidemark_core tidemark_warnings)

enable_testing()
add_subdirectory(tests)
