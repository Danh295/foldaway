#include "run_safety.hpp"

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

}  // namespace foldaway
