cmake_minimum_required(VERSION 3.28)
project(stowaway VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(STOWAWAY_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

include(cmake/Dependencies.cmake)

# Sanitizers apply to every target defined below, including tests.
if(STOWAWAY_SANITIZE)
  # Without -fno-sanitize-recover, UBSan prints an error and keeps going, so a test (and CI) can still pass.
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

configure_file(src/version.hpp.in ${CMAKE_BINARY_DIR}/generated/version.hpp @ONLY)

# Strict warnings for our own code only, never for fetched dependencies.
add_library(stowaway_warnings INTERFACE)
target_compile_options(stowaway_warnings INTERFACE -Wall -Wextra -Wpedantic -Werror)

add_library(stowaway_core STATIC src/cli.cpp src/config.cpp src/paths.cpp src/rule_engine.cpp)
target_include_directories(stowaway_core PUBLIC src PRIVATE ${CMAKE_BINARY_DIR}/generated)
target_link_libraries(stowaway_core PRIVATE CLI11::CLI11 tomlplusplus::tomlplusplus stowaway_warnings)

add_executable(stowaway src/main.cpp)
target_link_libraries(stowaway PRIVATE stowaway_core stowaway_warnings)

enable_testing()
add_subdirectory(tests)
