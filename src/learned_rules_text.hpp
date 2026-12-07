#pragma once
#include <filesystem>
#include <iosfwd>
#include <string>
#include <vector>

#include "rule.hpp"

namespace foldaway {

// How the CLI words a Learned rule (ticket 14, GLOSSARY.md: kept in the Record, never in the rules file).

// "Learned rule 3 (.xyz -> ~/Docs)", escaped for printing.
std::string describe_learned_rule(const LearnedRule& rule, const std::filesystem::path& home);

// One line for each Learned rule switched off because another for its extension was switched on or added.
void print_switched_off(const std::vector<LearnedRule>& off, const std::filesystem::path& home, std::ostream& out);

}  // namespace foldaway
