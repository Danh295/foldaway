#pragma once
#include <span>
#include <string>

#include "rule.hpp"

namespace foldaway {

// The RuleEngine: pure. File details in, the matching Rule (or nullptr for no match) out. It never touches the
// disk and never reads the clock. It does not look at dates: idle time is checked by the Planner after a Rule has
// matched, so a not-yet-idle file waits for its matching Rule and does not fall through to a later one.
//
// The first Rule in file order whose conditions all hold wins; ties are decided only by order.
//
// Decisions, each pinned by a test in tests/rule_engine_test.cpp:
//  - size bounds are inclusive;
//  - the extension is the text after the last dot ("archive.tar.gz" is "gz"); a leading dot (".bashrc") or a
//    trailing dot ("notes.") gives no extension; extension matching ignores case;
//  - the name glob uses fnmatch(3) on the whole name, ignores case, and "*" also matches a leading dot.
const Rule* first_matching_rule(const FileDetails& file, std::span<const Rule> rules);

// A file name's extension as Rules match it: the text after the last dot, lowercased; empty when there is none (no
// dot, a leading dot only, or a trailing dot).
std::string extension_of(const std::string& name);

}  // namespace foldaway
