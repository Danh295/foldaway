add_executable(foldaway_tests cli_test.cpp harness.cpp rules_check_test.cpp rule_engine_test.cpp dry_run_test.cpp planner_test.cpp filesystem_test.cpp readiness_test.cpp db_reader.cpp run_test.cpp mover_test.cpp
               safety_test.cpp safety_unit_test.cpp receipt_test.cpp undo_test.cpp review_test.cpp
               recovery_test.cpp status_test.cpp fix_test.cpp start_test.cpp why_test.cpp boundaries_test.cpp
               text_test.cpp hooks_test.cpp session_test.cpp
               unlocked_session_test.cpp rules_test.cpp planner_purposes_test.cpp
               planner_recheck_test.cpp record_test.cpp record_receipts_test.cpp record_story_test.cpp
               record_saves_test.cpp looking_test.cpp looking_plan_test.cpp mover_session_test.cpp
               record_edits_test.cpp tidying_test.cpp tidying_undo_test.cpp questions_test.cpp
               tidying_fix_test.cpp fix_learned_read_test.cpp
               tui_test.cpp tui_refresh_test.cpp)
target_include_directories(foldaway_tests PRIVATE .)
target_link_libraries(foldaway_tests PRIVATE GTest::gtest_main foldaway_tui foldaway_warnings sqlite3)
# The tests run the real program as a separate process; they learn where it is built from here.
target_compile_definitions(foldaway_tests PRIVATE FOLDAWAY_BIN="$<TARGET_FILE:foldaway>"
                                                   FOLDAWAY_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_dependencies(foldaway_tests foldaway)

include(GoogleTest)
# The timeout is an outer safeguard: a hung test fails after 30 s instead of blocking forever.
gtest_discover_tests(foldaway_tests PROPERTIES TIMEOUT 30)
