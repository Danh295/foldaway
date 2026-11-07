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
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

configure_file(src/version.hpp.in ${CMAKE_BINARY_DIR}/generated/version.hpp @ONLY)

add_library(stowaway_core STATIC src/cli.cpp)
target_include_directories(stowaway_core PUBLIC src ${CMAKE_BINARY_DIR}/generated)
target_link_libraries(stowaway_core PUBLIC CLI11::CLI11)
target_compile_options(stowaway_core PRIVATE -Wall -Wextra -Wpedantic -Werror)

add_executable(stowaway src/main.cpp)
target_link_libraries(stowaway PRIVATE stowaway_core)
target_compile_options(stowaway PRIVATE -Wall -Wextra -Wpedantic -Werror)

enable_testing()
add_subdirectory(tests)
