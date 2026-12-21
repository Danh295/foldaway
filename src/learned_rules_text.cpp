#include "learned_rules_text.hpp"

#include <ostream>
#include <vector>

#include "paths.hpp"
#include "printable.hpp"

namespace foldaway {

std::string describe_learned_rule(const LearnedRule& rule, const std::filesystem::path& home) {
  return "Learned rule " + std::to_string(rule.id) + " (." + printable(rule.extension) + " -> " +
         display_path(rule.destination, home) + ")";
}

void print_switched_off(const std::vector<LearnedRule>& off, const std::filesystem::path& home, std::ostream& out) {
  for (const LearnedRule& rule : off) {
    out << "Turned off " << describe_learned_rule(rule, home) << ".\n"
        << "Only one Learned rule is on for each extension.\n";
  }
}

}  // namespace foldaway
