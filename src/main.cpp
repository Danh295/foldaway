#include <iostream>
#include <string>
#include <vector>

#include "cli.hpp"
#include "hooks.hpp"
#include "paths.hpp"
#include "prompt.hpp"
#include "tui.hpp"

int main(int argc, char** argv) {
  std::vector<std::string> args(argv, argv + argc);
  // Bare `foldaway` opens the TUI, but only for a person: through a pipe either way it prints help (the CLI does).
  // Real terminals only: the test hook that takes a pipe as one is not asked.
  if (args.size() <= 1 && foldaway::input_is_terminal() && foldaway::output_is_terminal()) {
    return foldaway::tui::run(foldaway::home_folder(), foldaway::read_hooks());
  }
  return foldaway::run_cli(args, std::cout, std::cerr);
}
