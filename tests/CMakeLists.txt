add_executable(stowaway_tests cli_test.cpp harness.cpp)
target_include_directories(stowaway_tests PRIVATE .)
target_link_libraries(stowaway_tests PRIVATE GTest::gtest_main)
# The tests run the real program as a separate process; they learn where it is built from here.
target_compile_definitions(stowaway_tests PRIVATE STOWAWAY_BIN="$<TARGET_FILE:stowaway>")
add_dependencies(stowaway_tests stowaway)
target_compile_options(stowaway_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)

include(GoogleTest)
gtest_discover_tests(stowaway_tests)
