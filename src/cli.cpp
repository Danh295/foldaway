#include "cli.hpp"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

#include "version.hpp"

namespace stowaway {

int run_cli(std::span<const std::string> args, std::ostream& out, std::ostream& err) {
  CLI::App app{"Stowaway: sorts your files by your rules, and remembers every move.", "stowaway"};
  app.set_version_flag("--version", std::string("stowaway ") + STOWAWAY_VERSION);

  if (args.size() <= 1) {
    out << app.help();
    return 0;
  }

  // CLI11 wants the arguments after the program name, in reverse order.
  std::vector<std::string> rest(args.begin() + 1, args.end());
  std::reverse(rest.begin(), rest.end());
  try {
    app.parse(std::move(rest));
  } catch (const CLI::ParseError& e) {
    return app.exit(e, out, err);
  }
  return 0;
}

}  // namespace stowaway
