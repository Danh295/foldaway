add_executable(tidemark_tests cli_test.cpp harness.cpp rules_check_test.cpp rule_engine_test.cpp)
target_include_directories(tidemark_tests PRIVATE .)
target_link_libraries(tidemark_tests PRIVATE GTest::gtest_main tidemark_core tidemark_warnings)
# The tests run the real program as a separate process; they learn where it is built from here.
target_compile_definitions(tidemark_tests PRIVATE TIDEMARK_BIN="$<TARGET_FILE:tidemark>")
add_dependencies(tidemark_tests tidemark)

include(GoogleTest)
# The timeout is an outer safeguard: a hung test fails after 30 s instead of blocking forever.
gtest_discover_tests(tidemark_tests PROPERTIES TIMEOUT 30)
