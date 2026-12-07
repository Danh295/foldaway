#include "learned_rules.hpp"

#include <ostream>
#include <vector>

#include "paths.hpp"
#include "printable.hpp"

namespace foldaway {

std::string learned_rule_name(const LearnedRule& rule) {
  return "Learned rule " + std::to_string(rule.id) + " (." + rule.extension + ")";
}

std::string describe_learned_rule(const LearnedRule& rule, const std::filesystem::path& home) {
  return "Learned rule " + std::to_string(rule.id) + " (." + printable(rule.extension) + " -> " +
         display_path(rule.destination, home) + ")";
}

void print_switched_off(const std::vector<LearnedRule>& off, const std::filesystem::path& home, std::ostream& out) {
  for (const LearnedRule& rule : off) {
    out << "Turned off " << describe_learned_rule(rule, home) << ": only one Learned rule is on for each extension.\n";
  }
}

void print_learned_rules_kept(const Record& record, std::int64_t run_id, const std::filesystem::path& home,
                              std::ostream& out, std::ostream& err) {
  try {
    for (const LearnedRule& rule : record.learned_rules_added_by(run_id)) {
      if (!rule.enabled) continue;
      out << describe_learned_rule(rule, home) << " stays: undo never changes rules. "
          << "\"foldaway rules learned off " << rule.id << "\" turns it off.\n";
    }
  } catch (const DatabaseError& e) {
    err << "foldaway: " << printable(e.what()) << "\n";
  }
}

}  // namespace foldaway
