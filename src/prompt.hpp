#pragma once
#include <iosfwd>
#include <string>

namespace foldaway {

// Questions to the person at the terminal. Only `start`, `run --backlog` and `fix` ask; `run` itself never does.

// Whether standard input is a terminal, so a question can be asked and answered. A build with test hooks also takes
// FOLDAWAY_TEST_ASSUME_TERMINAL=1 as a terminal, so tests can feed answers through a pipe; a Release build never
// reads it.
bool can_prompt();

// The message for a command that needs to ask but has no terminal, naming it, such as "foldaway start".
std::string needs_terminal_message(const std::string& command);

// Prints question followed by " [y/N] " and reads one line. True only for "y" or "yes" (any letter case, spaces
// around ignored); anything else, an empty line or the end of input is No, the default.
bool ask_yes_no(std::istream& in, std::ostream& out, const std::string& question);

}  // namespace foldaway
