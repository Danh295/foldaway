#pragma once
#include <iosfwd>
#include <string>

namespace foldaway {

// Questions to the person at the terminal. Only `start`, `run --backlog` and `fix` ask; `run` itself never does.

// Whether the questions can be asked: standard input is a terminal. A test hook may say yes for a pipe instead
// (Hooks::assume_terminal in hooks.hpp); the caller asks both.
bool input_is_terminal();

// Whether standard output is a terminal. With input_is_terminal, what decides whether bare `foldaway` opens the TUI;
// no test hook answers for a pipe there.
bool output_is_terminal();

// The message for a command that needs to ask but has no terminal, naming it, such as "foldaway start".
std::string needs_terminal_message(const std::string& command);

// Whether standard error is a terminal, so a line saying what the program is waiting on reaches a person. A test hook
// may say yes for a pipe instead (Hooks::assume_terminal); the caller asks both.
bool error_is_terminal();

// Reads one answer line, without the line end or surrounding spaces. Empty at the end of input, after ending the
// prompt's line so what follows starts on its own.
std::string read_answer(std::istream& in, std::ostream& out);

// Prints question followed by " [y/N] " and reads one answer. True only for "y" or "yes" (any letter case);
// anything else, an empty line or the end of input is No, the default.
bool ask_yes_no(std::istream& in, std::ostream& out, const std::string& question);

}  // namespace foldaway
