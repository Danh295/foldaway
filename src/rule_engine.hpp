#pragma once
#include <chrono>
#include <span>

#include "rule.hpp"

namespace foldaway {

// The RuleEngine: pure. File details in, the matching Rule (or nullptr for no match) out. It never touches the
// disk and never reads the clock: `now` is passed in so tests can fix it.
//
// The first Rule in file order whose conditions all hold wins; ties are decided only by order.
//
// Decisions, each pinned by a test in tests/rule_engine_test.cpp:
//  - size and age bounds are inclusive; a file modified in the future is never old enough;
//  - a day is exactly 24 hours;
//  - the extension is the text after the last dot ("archive.tar.gz" is "gz"); a leading dot (".bashrc") or a
//    trailing dot ("notes.") gives no extension; extension matching ignores case;
//  - the name glob uses fnmatch(3) on the whole name, ignores case, and "*" also matches a leading dot.
const Rule* first_matching_rule(const FileDetails& file, std::span<const Rule> rules,
                                std::chrono::system_clock::time_point now);

}  // namespace foldaway
