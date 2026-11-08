add_executable(stowaway_tests cli_test.cpp harness.cpp rules_check_test.cpp rule_engine_test.cpp)
target_include_directories(stowaway_tests PRIVATE .)
target_link_libraries(stowaway_tests PRIVATE GTest::gtest_main stowaway_core stowaway_warnings)
# The tests run the real program as a separate process; they learn where it is built from here.
target_compile_definitions(stowaway_tests PRIVATE STOWAWAY_BIN="$<TARGET_FILE:stowaway>")
add_dependencies(stowaway_tests stowaway)

include(GoogleTest)
# The timeout is an outer safeguard: a hung test fails after 30 s instead of blocking forever.
gtest_discover_tests(stowaway_tests PROPERTIES TIMEOUT 30)
