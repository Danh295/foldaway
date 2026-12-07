#pragma once
#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <string>
#include <vector>

#include "database.hpp"
#include "record.hpp"
#include "rule.hpp"

namespace foldaway {

// Learned rules (ticket 14, GLOSSARY.md): kept in the database, never in the rules file.

// The name a Learned rule goes by in Receipts and the Plan: "Learned rule 3 (.xyz)".
std::string learned_rule_name(const LearnedRule& rule);

// "Learned rule 3 (.xyz -> ~/Docs)", escaped for printing.
std::string describe_learned_rule(const LearnedRule& rule, const std::filesystem::path& home);

// One line for each Learned rule switched off because another for its extension was switched on or added.
void print_switched_off(const std::vector<LearnedRule>& off, const std::filesystem::path& home, std::ostream& out);

}  // namespace foldaway
