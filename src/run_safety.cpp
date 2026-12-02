#include "run_safety.hpp"

#include <algorithm>
#include <cerrno>

#include "paths.hpp"
#include "printable.hpp"

namespace foldaway {

std::string source_problem_text(const SourceProblem& problem, const std::filesystem::path& home) {
  std::string message = "Source folder " + tilde_path(problem.folder, home) + " cannot be read: " +
                        problem.error.message();
  if (problem.error == std::error_code(EPERM, std::generic_category())) {
    message +=
        ". macOS has not given foldaway access to it. Try running \"foldaway run\" once in a terminal, or grant "
        "access in System Settings > Privacy & Security";
  }
  return message;
}

std::string source_problem_message(const SourceProblem& problem, const std::filesystem::path& home) {
  return printable(source_problem_text(problem, home));
}

std::vector<std::string> source_problem_lines(const Plan& plan, const std::filesystem::path& home) {
  std::vector<std::string> lines;
  for (const SourceProblem& problem : plan.problems) lines.push_back(source_problem_text(problem, home));
  return lines;
}

bool update_last_error(Database& database, const std::vector<std::string>& lines, Database::Time at,
                       std::ostream& err) {
  try {
    if (lines.empty()) {
      database.clear_last_error();
    } else {
      database.record_last_error(lines, at);
    }
  } catch (const DatabaseError& e) {
    err << "foldaway: could not save the last error: " << printable(e.what()) << "\n";
    return false;
  }
  return true;
}

int run_exit_status(const Plan& plan, const RunOutcome& outcome, bool scheduled) {
  if (!outcome.database_error.empty()) return 1;
  if (scheduled) return 0;
  const bool move_failed = std::any_of(outcome.moves.begin(), outcome.moves.end(), [](const MoveOutcome& m) {
    return m.skip == SkipReason::move_failed || m.needs_review;
  });
  return plan.problems.empty() && !move_failed ? 0 : 1;
}

}  // namespace foldaway
