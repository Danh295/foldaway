#include "prompt.hpp"
#include "text.hpp"

#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <istream>
#include <ostream>

namespace foldaway {

bool input_is_terminal() {
  return ::isatty(STDIN_FILENO) == 1;
}

bool output_is_terminal() {
  return ::isatty(STDOUT_FILENO) == 1;
}

bool error_is_terminal() {
  return ::isatty(STDERR_FILENO) == 1;
}

std::string needs_terminal_message(const std::string& command) {
  return "\"" + command + "\" asks a question, so it needs a terminal. Run it in Terminal.";
}

std::string read_answer(std::istream& in, std::ostream& out) {
  out << std::flush;
  std::string line;
  if (!std::getline(in, line)) {
    out << "\n";
    return "";
  }
  const auto blank = [](unsigned char c) { return std::isspace(c) != 0; };
  line.erase(line.begin(), std::find_if_not(line.begin(), line.end(), blank));
  line.erase(std::find_if_not(line.rbegin(), line.rend(), blank).base(), line.end());
  return line;
}

bool ask_yes_no(std::istream& in, std::ostream& out, const std::string& question) {
  out << question << " [y/N] ";
  const std::string line = lowercase(read_answer(in, out));
  return line == "y" || line == "yes";
}

}  // namespace foldaway
