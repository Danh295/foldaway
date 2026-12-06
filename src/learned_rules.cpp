#include "learned_rules.hpp"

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

void append_learned_rules(Database& database, RulesFile& rules) {
  for (const LearnedRule& learned : database.learned_rules()) {
    if (!learned.enabled) continue;
    Rule rule;
    rule.name = learned_rule_name(learned);
    rule.destination = learned.destination;
    rule.extensions = {learned.extension};
    rule.learned_id = learned.id;
    rules.rules.push_back(std::move(rule));
  }
}

void print_switched_off(const std::vector<LearnedRule>& off, const std::filesystem::path& home, std::ostream& out) {
  for (const LearnedRule& rule : off) {
    out << "Turned off " << describe_learned_rule(rule, home) << ": only one Learned rule is on for each extension.\n";
  }
}

int rules_learned_command(const std::filesystem::path& home, std::optional<LearnedSwitch> change, std::ostream& out,
                          std::ostream& err) {
  try {
    const std::optional<UnlockedSession> session = UnlockedSession::open(home);
    Database* const database = session ? &session->database() : nullptr;
    if (change) {
      std::vector<LearnedRule> off;
      const std::optional<LearnedRule> rule =
          database ? database->switch_learned_rule(change->id, change->on, off) : std::nullopt;
      if (!rule) {
        err << "There is no Learned rule " << change->id << ". \"foldaway rules learned\" lists them.\n";
        return 1;
      }
      out << describe_learned_rule(*rule, home) << " is now " << (rule->enabled ? "on" : "off") << ".\n";
      print_switched_off(off, home, out);
      return 0;
    }
    const std::vector<LearnedRule> rules = database ? database->learned_rules() : std::vector<LearnedRule>{};
    if (rules.empty()) {
      out << "No Learned rules yet. \"foldaway fix <file>\" can add one.\n";
      return 0;
    }
    for (const LearnedRule& rule : rules) {
      out << rule.id << "  " << (rule.enabled ? "on " : "off") << "  ." << printable(rule.extension) << " -> "
          << display_path(rule.destination, home) << "  (added by Run " << rule.created_by_run << ")\n";
    }
    out << "Learned rules come after the Rules in your rules file and use its top-level idle_hours. Turn one off "
           "with \"foldaway rules learned off <id>\".\n";
    return 0;
  } catch (const SessionError& e) {
    err << "foldaway: " << printable(e.what()) << "\n";
    return 1;
  } catch (const DatabaseError& e) {
    err << "foldaway: " << printable(e.what()) << "\n";
    return 1;
  }
}

void print_learned_rules_kept(Database& database, std::int64_t run_id, const std::filesystem::path& home,
                              std::ostream& out, std::ostream& err) {
  try {
    for (const LearnedRule& rule : database.learned_rules_added_by(run_id)) {
      if (!rule.enabled) continue;
      out << describe_learned_rule(rule, home) << " stays: undo never changes rules. "
          << "\"foldaway rules learned off " << rule.id << "\" turns it off.\n";
    }
  } catch (const DatabaseError& e) {
    err << "foldaway: " << printable(e.what()) << "\n";
  }
}

}  // namespace foldaway
