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

// `rules learned off <id>` and `on <id>` switch one Learned rule (a Record edit; ticket 32 reshapes it as a report).
// The list is Looking's (looking.hpp). Never makes a database. Returns the exit status.
struct LearnedSwitch {
  std::int64_t id = 0;
  bool on = false;
};
int switch_learned_rule_command(const std::filesystem::path& home, LearnedSwitch change, std::ostream& out,
                                std::ostream& err);

// After an undo of Run run_id: one line for each enabled Learned rule that Run added, saying it stays and how to turn
// it off (story 43). Prints nothing for other Runs.
void print_learned_rules_kept(const Record& record, std::int64_t run_id, const std::filesystem::path& home,
                              std::ostream& out, std::ostream& err);

}  // namespace foldaway
