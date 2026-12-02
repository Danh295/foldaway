#pragma once
#include <filesystem>
#include <ostream>
#include <string>

#include "database.hpp"
#include "mover.hpp"
#include "planner.hpp"

namespace foldaway {

// A Source folder that could not be read, as printed and as saved for `status`: the folder, the system's words and,
// for a folder macOS has not given foldaway access to (EPERM, which a reset or denied grant gives with no prompt),
// what to try.
std::string source_problem_message(const SourceProblem& problem, const std::filesystem::path& home);

// Saves the Plan's Source-folder problems, if any, as the last error with its time (ADR 0006), so a timer Run that
// could not read Downloads is not silent. A later error replaces it. Called after the Moves, so failing to save it
// never stops the readable Source folders being tidied. Returns false (having said why on err) when it could not be
// saved, which the caller counts as the record not being written.
bool record_last_error(Database& database, const Plan& plan, const std::filesystem::path& home, Database::Time at,
                       std::ostream& err);

// The exit status of a real `run`. A manual run exits 1 when a Source folder could not be read, a Move ended in
// "move failed" or needs review, or the record could not be written. A scheduled run (`--scheduled`, from the timer)
// exits 0 for what is already in the record (the last error, failed and needs-review Moves), so the timer's log is not filled with failures
// nobody reads; it exits 1 only when the record itself could not be written.
int run_exit_status(const Plan& plan, const RunOutcome& outcome, bool scheduled);

}  // namespace foldaway
