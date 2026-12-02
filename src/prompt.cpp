#include "prompt.hpp"

#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <istream>
#include <ostream>
#include <string_view>

namespace foldaway {

bool input_is_terminal() {
#ifdef FOLDAWAY_TEST_HOOKS
  if (const char* value = std::getenv("FOLDAWAY_TEST_ASSUME_TERMINAL"); value && std::string_view(value) == "1") {
    return true;
  }
#endif
  return ::isatty(STDIN_FILENO) == 1;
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
  std::string line = read_answer(in, out);
  std::transform(line.begin(), line.end(), line.begin(), [](unsigned char c) { return std::tolower(c); });
  return line == "y" || line == "yes";
}

}  // namespace foldaway
