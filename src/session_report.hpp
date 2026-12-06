#pragma once
#include <filesystem>
#include <iosfwd>
#include <string>

#include "mover.hpp"
#include "session.hpp"

namespace foldaway {

// How the CLI words what a locked Session reports: its before-anything errors and Recovery's outcome.

// The line (without its newline) the CLI prints on stderr for a SessionError. For lock_held it is the "Another
// foldaway command" message; a caller that asked to give up quietly never gets that error.
std::string session_error_line(const SessionError& error, const std::filesystem::path& home);

// Prints what Recovery found, on stdout: each stopped Run once, oldest first, with what was found for each of its
// Moves still planned. Nothing when there was nothing to settle.
void print_recovery(const RecoveryOutcome& outcome, const std::filesystem::path& home, std::ostream& out);

}  // namespace foldaway
