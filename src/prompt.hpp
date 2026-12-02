#pragma once
#include <iosfwd>
#include <string>

namespace foldaway {

// Questions to the person at the terminal. Only `start`, `run --backlog` and `fix` ask; `run` itself never does.

// Whether the questions can be asked: standard input is a terminal. Only in a build with test hooks,
// FOLDAWAY_TEST_ASSUME_TERMINAL=1 says yes for a pipe, so the tests can give answers; a shipped build never reads it.
bool input_is_terminal();

// The message for a command that needs to ask but has no terminal, naming it, such as "foldaway start".
std::string needs_terminal_message(const std::string& command);

// Reads one answer line, without the line end or surrounding spaces. Empty at the end of input, after ending the
// prompt's line so what follows starts on its own.
std::string read_answer(std::istream& in, std::ostream& out);

// Prints question followed by " [y/N] " and reads one answer. True only for "y" or "yes" (any letter case);
// anything else, an empty line or the end of input is No, the default.
bool ask_yes_no(std::istream& in, std::ostream& out, const std::string& question);

}  // namespace foldaway
