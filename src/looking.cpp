#include "looking.hpp"

#include <algorithm>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

#include "paths.hpp"
#include "session.hpp"

namespace foldaway::looking {
namespace {

// Opens an unlocked Session and asks its Record, or gives back what an empty Record holds when there is no Record yet.
// Turns both ways the Record can fail to be read (opening, a read after opening) into RecordUnreadable, with the
// same raw words.
template <typename Read>
auto read_record(const std::filesystem::path& home, Read read) -> decltype(read(std::declval<const Record&>())) {
  try {
    const std::optional<UnlockedSession> session = UnlockedSession::open(home);
    if (!session) return {};
    return read(session->record().reads());
  } catch (const SessionError& e) {
    throw RecordUnreadable(e.what());
  } catch (const DatabaseError& e) {
    throw RecordUnreadable(e.what());
  }
}

// The rules file's path when there is none and the last error does not already say so.
std::optional<std::filesystem::path> missing_rules_file(const std::filesystem::path& home, const StatusFacts& facts) {
  std::filesystem::path path = rules_file_path(home);
  std::error_code error;
  if (std::filesystem::symlink_status(path, error).type() != std::filesystem::file_type::not_found) return {};
  if (facts.last_error) {
    for (const std::string& line : facts.last_error->lines) {
      if (line.starts_with("No rules file yet at ")) return {};
    }
  }
  return path;
}

// What the user asked `why` about: a path (with "~/" expanded, relative from the working directory) or a bare name.
FileLookup read_target(const std::string& text, const std::filesystem::path& home) {
  if (text.find('/') == std::string::npos) return FileLookup::by_name(text);
  std::filesystem::path path = expand_home(text, home);
  std::error_code ec;
  if (path.is_relative()) {
    const std::filesystem::path absolute = std::filesystem::absolute(path, ec);
    if (!ec) path = absolute;
  }
  path = path.lexically_normal();
  if (!path.has_filename() && path.has_relative_path()) path = path.parent_path();
  return FileLookup::by_path(path);
}

// A Skip reason that says the Rule's destination cannot be used at all, whatever file comes along.
bool unusable_destination(SkipReason reason) {
  switch (reason) {
    case SkipReason::different_disk:
    case SkipReason::already_in_destination:
    case SkipReason::destination_not_a_folder:
    case SkipReason::destination_reserved:
    case SkipReason::destination_unchecked:
    case SkipReason::destination_is_source:
      return true;
    default:
      return false;
  }
}

// The Rule a Decision names: the first by that name, as the RuleEngine tries them in order.
const Rule* rule_named(const RulesFile& rules, const std::string& name) {
  for (const Rule& rule : rules.rules) {
    if (rule.name == name) return &rule;
  }
  return nullptr;
}

// The Learned rule that left d alone because its destination cannot be used at all, if that is why.
std::optional<LearnedRule> stuck_learned_rule(const Decision& d, const RulesFile& rules) {
  if (!d.skip || !unusable_destination(*d.skip) || d.rule_name.empty()) return std::nullopt;
  const Rule* rule = rule_named(rules, d.rule_name);
  if (!rule || !rule->learned_id) return std::nullopt;
  LearnedRule learned;
  learned.id = *rule->learned_id;
  learned.extension = rule->extensions.empty() ? std::string() : rule->extensions.front();
  learned.destination = rule->destination;
  return learned;
}

}  // namespace

StatusReport status(const std::filesystem::path& home, const std::string& launchctl) {
  StatusReport report;
  report.record = read_record(home, [](const Record& record) { return record.status(); });
  report.no_rules_file = missing_rules_file(home, report.record);
  report.timer = service_state(launchctl);
  return report;
}

LogReport log(const std::filesystem::path& home) {
  auto [receipts, learned] = read_record(home, [](const Record& record) {
    return std::make_pair(record.receipts(), record.learned_rules());
  });
  // Each Rule's place: the rules file's (only when there is one that can be used) first, then the Learned rules',
  // oldest first. A name in both keeps the rules file's place.
  std::map<std::string, std::size_t> place;
  const Rules rules = Rules::read(home, RulesPurpose::preview);
  const bool defaults = std::ranges::any_of(rules.notices(), [](const RulesNotice& n) {
    return n.kind == RulesNotice::Kind::using_default_rules;
  });
  if (rules.usable() && !defaults) {
    for (const Rule& rule : rules.file().rules) place.try_emplace(rule.name, place.size());
  }
  for (const LearnedRule& rule : learned) place.try_emplace(learned_rule_name(rule), place.size());
  const auto place_of = [&](const ReceiptFacts::Group& g) {
    const auto it = place.find(g.rule_name);
    return it == place.end() ? place.size() : it->second;
  };
  for (ReceiptFacts& receipt : receipts) {
    std::ranges::stable_sort(receipt.groups, {}, place_of);
  }
  return LogReport{std::move(receipts)};
}

LearnedRulesReport learned_rules(const std::filesystem::path& home) {
  return LearnedRulesReport{read_record(home, [](const Record& record) { return record.learned_rules(); })};
}

DryRunReport dry_run(const std::filesystem::path& home, Rules& rules, const Clock& clock, const Hooks& hooks) {
  DryRunReport report;
  const Filesystem& filesystem = UnlockedSession::filesystem();
  report.left_out = rules.leave_out_own_data_folder(filesystem);
  PreviewPlan preview = Planner::preview(home, rules, filesystem, clock, hooks, "the dry run");
  report.warning = std::move(preview.warning);
  report.plan = std::move(preview.plan);
  return report;
}

UnsortedReport unsorted(const std::filesystem::path& home, Rules& rules, const Clock& clock) {
  UnsortedReport report;
  const Filesystem& filesystem = UnlockedSession::filesystem();
  report.left_out = rules.leave_out_own_data_folder(filesystem);
  // A file a Learned rule matches is not unsorted.
  try {
    if (const std::optional<UnlockedSession> session = UnlockedSession::open(home)) {
      rules.add_learned_rules(session->record().reads());
    }
  } catch (const SessionError& e) {
    report.learned_rules_unreadable = e.what();
  } catch (const DatabaseError& e) {
    report.learned_rules_unreadable = e.what();
  }
  Plan plan = Planner::match_only(rules.file(), filesystem, clock);
  for (const Decision& d : plan.decisions) {
    if (d.skip == SkipReason::no_matching_rule) report.files.push_back(d.source);
  }
  report.problems = std::move(plan.problems);
  return report;
}

WhyReport why(const std::filesystem::path& home, Rules& rules, const std::string& target, const Clock& clock,
              const Hooks& hooks) {
  WhyReport report;
  const Filesystem& filesystem = UnlockedSession::filesystem();
  report.left_out = rules.leave_out_own_data_folder(filesystem);
  PreviewPlan preview = Planner::preview(home, rules, filesystem, clock, hooks, "\"foldaway why\"");
  report.warning = std::move(preview.warning);
  const FileLookup lookup = read_target(target, home);
  try {
    if (const std::optional<UnlockedSession> session = UnlockedSession::open(home)) {
      report.stories = session->record().file_stories(lookup);
    }
  } catch (const SessionError& e) {
    report.history_unreadable = e.what();
  } catch (const DatabaseError& e) {
    report.history_unreadable = e.what();
  }
  for (const Decision& d : preview.plan.decisions) {
    if (lookup.matches(d.source)) report.items.push_back(WhyItem{d, stuck_learned_rule(d, rules.file())});
  }
  report.problems = std::move(preview.plan.problems);
  return report;
}

}  // namespace foldaway::looking
