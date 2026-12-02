#pragma once
#include <filesystem>
#include <ostream>
#include <string>
#include <vector>

#include "database.hpp"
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

// Saves lines (plain text, one per problem) as the last error with its time (ADR 0006), so a timer Run that could not
// read Downloads or its rules file is not silent; a later error replaces it. With no lines it forgets the last error,
// for a Run that read every Source folder. Called after the Moves, so failing to save it never stops the readable
// Source folders being tidied. Returns false (having said why on err) when the record could not be written, which the
// caller counts as the record not being written.
bool update_last_error(Database& database, const std::vector<std::string>& lines, Database::Time at,
                       std::ostream& err);

// The exit status of a real `run`. A manual run exits 1 when a Source folder could not be read, a Move ended in
// "move failed" or needs review, or the record could not be written. A scheduled run (`--scheduled`, from the timer)
// exits 0 for what is already in the record (the last error, failed and needs-review Moves), so the timer's log is not filled with failures
// nobody reads; it exits 1 only when the record itself could not be written.
int run_exit_status(const Plan& plan, const RunOutcome& outcome, bool scheduled);

}  // namespace foldaway
