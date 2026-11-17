#pragma once
#include <iosfwd>
#include <span>
#include <string>

namespace foldaway {

// Runs the command line with the given arguments (argv[0] first) and returns the exit status.
int run_cli(std::span<const std::string> args, std::ostream& out, std::ostream& err);

}  // namespace foldaway
