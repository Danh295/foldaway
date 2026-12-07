#include "why_command.hpp"

#include <optional>
#include <ostream>
#include <system_error>
#include <vector>

#include "database.hpp"
#include "learned_rules.hpp"
#include "local_time.hpp"
#include "paths.hpp"
#include "printable.hpp"
#include "record.hpp"
#include "session.hpp"
#include "run_safety.hpp"

namespace foldaway {
namespace {

// What the user asked about: a path (with "~/" expanded, relative from the working directory) or a bare name.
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

void print_story_move(const StoryMove& step, const std::filesystem::path& home, std::ostream& out) {
  const MoveRecord& m = step.move;
  out << "  Run " << step.run_id << ", " << local_time(step.run_started_at) << ": " << display_path(m.original, home)
      << " -> " << display_path(m.destination, home);
  if (step.run_kind == RunKind::fix) {
    out << " (moved by \"foldaway fix\")";
  } else {
    out << " (Rule \"" << printable(m.rule_name) << "\")";
  }
  if (m.state == MoveState::undone) {
    out << "; put back";
    if (m.put_back_by) out << " by Run " << *m.put_back_by;
  } else if (m.state == MoveState::needs_review) {
    out << "; outcome unknown, needs review" << (m.resolved ? " (marked resolved)" : "");
  } else if (m.state == MoveState::planned) {
    out << "; not finished (the Run stopped before recording it)";
  } else if (m.state == MoveState::failed) {
    out << "; not moved: " << printable(m.reason);
  }
  out << "\n";
}

// Prints every story of Moves that touched the file, newest story first. Returns how many were printed.
std::size_t print_history(const std::vector<FileStory>& stories, const std::filesystem::path& home,
                          std::ostream& out) {
  std::size_t printed = 0;
  for (const FileStory& story : stories) {
    if (printed++ > 0) out << "\n";
    out << "Moved by foldaway:\n";
    for (const StoryMove& step : story) print_story_move(step, home, out);
  }
  return printed;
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

void print_decision(const Decision& d, const RulesFile& rules, const std::filesystem::path& home, std::ostream& out) {
  out << "  " << printable(d.source.filename().string()) << ": ";
  if (d.moves()) {
    out << "the next Run would move it to " << display_path(d.destination, home) << " (Rule \""
        << printable(d.rule_name) << "\")\n";
    return;
  }
  out << "left alone, " << describe(*d.skip);
  if (!d.detail.empty()) out << " (" << printable(d.detail) << ")";
  if (!d.rule_name.empty()) out << " (Rule \"" << printable(d.rule_name) << "\")";
  out << "\n";
  // A Learned rule whose folder cannot be used leaves its files alone on every Run, and `run` says no more than the
  // Skip reason, so this is where it is explained.
  const Rule* rule = d.rule_name.empty() ? nullptr : rule_named(rules, d.rule_name);
  if (rule && rule->learned_id && unusable_destination(*d.skip)) {
    LearnedRule learned;
    learned.id = *rule->learned_id;
    learned.extension = rule->extensions.empty() ? std::string() : rule->extensions.front();
    learned.destination = rule->destination;
    out << "  " << describe_learned_rule(learned, home)
        << " cannot use its folder now, so every Run leaves these files alone. Make the folder usable again, or "
           "turn the Learned rule off with \"foldaway rules learned off "
        << learned.id << "\".\n";
  }
}

// Prints what the fresh Plan says about each matching item, under its Source folder. Returns how many were found.
std::size_t print_plan(const Plan& plan, const RulesFile& rules, const FileLookup& lookup,
                       const std::filesystem::path& home, std::ostream& out, bool after_history) {
  std::size_t found = 0;
  const std::filesystem::path* heading = nullptr;
  for (const Decision& d : plan.decisions) {
    if (!lookup.matches(d.source)) continue;
    if (!heading || *heading != d.source_folder) {
      if (found == 0 && after_history) out << "\n";
      heading = &d.source_folder;
      out << "Now in Source folder " << display_path(d.source_folder, home) << ":\n";
    }
    ++found;
    print_decision(d, rules, home, out);
  }
  return found;
}

}  // namespace

int why_command(const std::filesystem::path& home, const Plan& plan, const RulesFile& rules, const std::string& target,
                std::ostream& out, std::ostream& err) {
  const FileLookup lookup = read_target(target, home);
  std::vector<FileStory> stories;
  bool history_read = true;
  try {
    if (const std::optional<UnlockedSession> session = UnlockedSession::open(home)) {
      stories = session->record().file_stories(lookup);
    }
  } catch (const SessionError& e) {
    history_read = false;
    err << "foldaway: " << printable(e.what()) << "; what foldaway moved cannot be read.\n";
  } catch (const DatabaseError& e) {
    history_read = false;
    err << "foldaway: " << printable(e.what()) << "; what foldaway moved cannot be read.\n";
  }
  const std::size_t printed = print_history(stories, home, out);
  const std::size_t items = print_plan(plan, rules, lookup, home, out, printed > 0);
  // A Source folder that could not be read may hold the file, so it is always reported.
  for (const SourceProblem& p : plan.problems) err << source_problem_message(p, home) << "\n";
  if (printed + items > 0) return 0;
  if (!history_read) {
    // Not "no record": the record could not be read at all.
    err << "\"" << printable(target) << "\" is not in a Source folder it could read, and foldaway's record cannot be "
           "read to tell whether it moved it.\n";
    return 1;
  }
  err << "foldaway has no record of moving \"" << printable(target)
      << "\", and it is not in a Source folder it could read.\n";
  return 1;
}

}  // namespace foldaway
