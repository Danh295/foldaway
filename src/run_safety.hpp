#pragma once
#include <filesystem>
#include <string>
#include <vector>

#include "mover.hpp"
#include "planner.hpp"

namespace foldaway {

// A Source folder that could not be read, as saved for `status`: the folder, the system's words and, for a folder
// macOS has not given foldaway access to (EPERM, which a reset or denied grant gives with no prompt), what to try.
// Plain text, not escaped: source_problem_message is the same escaped for printing.
std::string source_problem_text(const SourceProblem& problem, const std::filesystem::path& home);
std::string source_problem_message(const SourceProblem& problem, const std::filesystem::path& home);
// source_problem_text for each Source folder the Plan could not read, in order: one line each.
std::vector<std::string> source_problem_lines(const Plan& plan, const std::filesystem::path& home);

}  // namespace foldaway
