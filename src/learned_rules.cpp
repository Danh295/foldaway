#include "learned_rules.hpp"

#include <optional>
#include <ostream>
#include <vector>

#include "paths.hpp"
#include "printable.hpp"
#include "session.hpp"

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

int switch_learned_rule_command(const std::filesystem::path& home, LearnedSwitch change, std::ostream& out,
                                std::ostream& err) {
  try {
    const std::optional<UnlockedSession> session = UnlockedSession::open(home);
    const std::optional<LearnedRuleSwitched> switched =
        session ? session->record().switch_learned_rule(change.id, change.on) : std::nullopt;
    if (!switched) {
      err << "There is no Learned rule " << change.id << ". \"foldaway rules learned\" lists them.\n";
      return 1;
    }
    out << describe_learned_rule(switched->rule, home) << " is now " << (switched->rule.enabled ? "on" : "off")
        << ".\n";
    print_switched_off(switched->switched_off, home, out);
    return 0;
  } catch (const SessionError& e) {
    err << "foldaway: " << printable(e.what()) << "\n";
    return 1;
  } catch (const DatabaseError& e) {
    err << "foldaway: " << printable(e.what()) << "\n";
    return 1;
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
