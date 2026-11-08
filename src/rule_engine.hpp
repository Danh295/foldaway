#pragma once
#include <chrono>
#include <span>

#include "rule.hpp"

namespace stowaway {

// The RuleEngine: pure. File details in, the matching Rule (or nullptr for no match) out. It never touches the
// disk and never reads the clock: `now` is passed in so tests can fix it.
//
// The first Rule in file order whose conditions all hold wins; ties are decided only by order.
//
// Decisions that are yours to make and test (see ticket 02):
//  - are the size and age boundaries inclusive or exclusive?
//  - what is the "extension" of ".bashrc" or "archive.tar.gz", and is matching case-insensitive?
//  - which glob function (fnmatch(3) is available), and is the name glob case-sensitive?
//  - is a "day" exactly 24 hours?
const Rule* first_matching_rule(const FileDetails& file, std::span<const Rule> rules,
                                std::chrono::system_clock::time_point now);

}  // namespace stowaway
