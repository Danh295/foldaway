#include "why_command.hpp"

#include <algorithm>
#include <map>
#include <optional>
#include <ostream>
#include <set>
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
#include "text.hpp"

namespace foldaway {
namespace {

// What the user asked about: a path, or a bare name.
struct Target {
  bool is_path = false;
  std::filesystem::path path;  // absolute, when is_path
  std::string folded_name;     // the name, folded as a Mac disk compares names
};

Target read_target(const std::string& text, const std::filesystem::path& home) {
  Target target;
  if (text.find('/') == std::string::npos) {
    target.folded_name = fold_name(text);
    return target;
  }
  target.is_path = true;
  std::filesystem::path path = expand_home(text, home);
  std::error_code ec;
  if (path.is_relative()) {
    const std::filesystem::path absolute = std::filesystem::absolute(path, ec);
    if (!ec) path = absolute;
  }
  target.path = path.lexically_normal();
  if (!target.path.has_filename() && target.path.has_relative_path()) target.path = target.path.parent_path();
  target.folded_name = fold_name(target.path.filename().string());
  return target;
}

// A path as a Mac disk compares it: the folder above with its links followed (so /var and /private/var agree) and
// the name folded. Never looks at the file itself, which may be gone.
std::string path_key(const std::filesystem::path& path) {
  const std::filesystem::path normal = path.lexically_normal();
  std::error_code ec;
  std::filesystem::path folder = std::filesystem::weakly_canonical(normal.parent_path(), ec);
  if (ec) folder = normal.parent_path();
  return fold_name((folder / normal.filename()).string());
}

class Matcher {
 public:
  explicit Matcher(Target target) : target_(std::move(target)) {
    if (target_.is_path) key_ = path_key(target_.path);
  }
  bool matches(const std::filesystem::path& path) const {
    if (fold_name(path.filename().string()) != target_.folded_name) return false;
    return !target_.is_path || path_key(path) == key_;
  }

 private:
  Target target_;
  std::string key_;
};

// One Move of a sort or fix Run, with its Run.
struct HistoryMove {
  const RunRecord* run = nullptr;
  const MoveRecord* move = nullptr;
};

// A Move that carried the file to its destination. An undone one counts: a fix can only start from a done Move's
// destination (fix_command refuses any other file outside a Source folder), and undoing that fix later marks the Move
// it replaced undone too, so the chain must still pass through it.
bool happened(const MoveRecord& m) { return counts_as_moved(m.state); }

void print_history_move(const HistoryMove& h, const std::filesystem::path& home, std::ostream& out) {
  const MoveRecord& m = *h.move;
  out << "  Run " << h.run->id << ", " << local_time(h.run->started_at) << ": " << display_path(m.original, home)
      << " -> " << display_path(m.destination, home);
  if (h.run->kind == RunKind::fix) {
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

// Prints every story of Moves that touched the file. A story is a chain of Moves joined where a fix Move starts from
// the destination of an earlier Move that happened. Returns how many stories were printed.
std::size_t print_history(const std::vector<RunRecord>& runs, const Matcher& matcher,
                          const std::filesystem::path& home, std::ostream& out) {
  // Every Move of a sort or fix Run, oldest first. An undo Run's Moves are told through "put back by Run N".
  std::vector<HistoryMove> moves;
  for (const RunRecord& run : runs) {
    if (run.kind == RunKind::undo) continue;
    for (const MoveRecord& m : run.moves) moves.push_back({&run, &m});
  }
  std::sort(moves.begin(), moves.end(),
            [](const HistoryMove& a, const HistoryMove& b) { return a.move->id < b.move->id; });

  // previous[i]: the Move a fix Move i carried on from (the latest earlier Move that happened and ended where i
  // started); next is the reverse.
  std::vector<std::optional<std::size_t>> previous(moves.size());
  std::map<std::size_t, std::size_t> next;
  for (std::size_t i = 0; i < moves.size(); ++i) {
    // A fix Move that did not happen (failed, unfinished, needs review) stands as its own story, so it never takes
    // the place of a later fix of the same file that did.
    if (moves[i].run->kind != RunKind::fix || !happened(*moves[i].move)) continue;
    // Names are compared first and whole paths (which look at the disk) only when the names agree, so a long history
    // costs little.
    const std::string name = fold_name(moves[i].move->original.filename().string());
    std::optional<std::string> start;
    for (std::size_t j = i; j-- > 0;) {
      if (!happened(*moves[j].move) || fold_name(moves[j].move->destination.filename().string()) != name) continue;
      if (!start) start = path_key(moves[i].move->original);
      if (path_key(moves[j].move->destination) != *start) continue;
      if (next.contains(j)) break;  // already carried on by a later fix: the chain cannot fork
      previous[i] = j;
      next[j] = i;
      break;
    }
  }

  // The first Move of each story that touches the file, newest story first.
  std::set<std::size_t> starts;
  for (std::size_t i = 0; i < moves.size(); ++i) {
    if (!matcher.matches(moves[i].move->original) && !matcher.matches(moves[i].move->destination)) continue;
    std::size_t start = i;
    while (previous[start]) start = *previous[start];
    starts.insert(start);
  }
  std::size_t printed = 0;
  for (auto it = starts.rbegin(); it != starts.rend(); ++it) {
    if (printed++ > 0) out << "\n";
    out << "Moved by foldaway:\n";
    for (std::optional<std::size_t> at = *it; at;) {
      print_history_move(moves[*at], home, out);
      const auto found = next.find(*at);
      at = found == next.end() ? std::nullopt : std::optional<std::size_t>(found->second);
    }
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
std::size_t print_plan(const Plan& plan, const RulesFile& rules, const Matcher& matcher,
                       const std::filesystem::path& home, std::ostream& out, bool after_history) {
  std::size_t found = 0;
  const std::filesystem::path* heading = nullptr;
  for (const Decision& d : plan.decisions) {
    if (!matcher.matches(d.source)) continue;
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
  const Matcher matcher(read_target(target, home));
  std::vector<RunRecord> runs;
  bool history_read = true;
  try {
    if (const std::optional<UnlockedSession> session = UnlockedSession::open(home)) {
      runs = session->database().runs_newest_first();
    }
  } catch (const SessionError& e) {
    history_read = false;
    err << "foldaway: " << printable(e.what()) << "; what foldaway moved cannot be read.\n";
  } catch (const DatabaseError& e) {
    history_read = false;
    err << "foldaway: " << printable(e.what()) << "; what foldaway moved cannot be read.\n";
  }
  const std::size_t stories = print_history(runs, matcher, home, out);
  const std::size_t items = print_plan(plan, rules, matcher, home, out, stories > 0);
  // A Source folder that could not be read may hold the file, so it is always reported.
  for (const SourceProblem& p : plan.problems) err << source_problem_message(p, home) << "\n";
  if (stories + items > 0) return 0;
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
