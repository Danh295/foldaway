#pragma once
#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <optional>
#include <string>
#include <vector>

#include "config.hpp"
#include "database.hpp"
#include "rule.hpp"

namespace foldaway {

// Learned rules (ticket 14, GLOSSARY.md): kept in the database, never in the rules file.

// The name a Learned rule goes by in Receipts and the Plan: "Learned rule 3 (.xyz)".
std::string learned_rule_name(const LearnedRule& rule);

// "Learned rule 3 (.xyz -> ~/Docs)", escaped for printing.
std::string describe_learned_rule(const LearnedRule& rule, const std::filesystem::path& home);

// One line for each Learned rule switched off because another for its extension was switched on or added.
void print_switched_off(const std::vector<LearnedRule>& off, const std::filesystem::path& home, std::ostream& out);

// Adds the enabled Learned rules after the hand-written Rules, so they lose every tie, with no idle time of their own,
// so the rules file's top-level one applies. Throws DatabaseError if they cannot be read.
void append_learned_rules(Database& database, RulesFile& rules);

// `rules learned` (switch empty) lists every Learned rule with its number; `rules learned off <id>` and `on <id>`
// switch one. Never makes a database. Returns the exit status.
struct LearnedSwitch {
  std::int64_t id = 0;
  bool on = false;
};
int rules_learned_command(const std::filesystem::path& home, std::optional<LearnedSwitch> change, std::ostream& out,
                          std::ostream& err);

// After an undo of Run run_id: one line for each enabled Learned rule that Run added, saying it stays and how to turn
// it off (story 43). Prints nothing for other Runs.
void print_learned_rules_kept(Database& database, std::int64_t run_id, const std::filesystem::path& home,
                              std::ostream& out, std::ostream& err);

}  // namespace foldaway
