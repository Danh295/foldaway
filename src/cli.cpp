#include "cli.hpp"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <filesystem>
#include <system_error>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

#include "config.hpp"
#include "paths.hpp"
#include "version.hpp"

namespace stowaway {
namespace {

// `rules check`: make sure a rules file exists, then report whether it is valid. Returns the exit status.
int rules_check(const std::filesystem::path& home, std::ostream& out, std::ostream& err) {
  const std::filesystem::path path = rules_file_path(home);
  try {
    if (ensure_default_rules_file(path)) out << "Created a default rules file at " << path.string() << "\n";
  } catch (const std::system_error& e) {
    err << e.what() << "\n";
    return 1;
  }

  LoadResult loaded = load_rules_file(path, home);
  if (!loaded.ok()) {
    for (const Problem& p : loaded.problems) {
      err << path.string();
      if (p.line > 0) err << ":" << p.line;
      err << ": ";
      if (!p.rule_name.empty()) err << "Rule \"" << p.rule_name << "\": ";
      err << p.message << "\n";
    }
    err << loaded.problems.size() << (loaded.problems.size() == 1 ? " problem" : " problems") << " found in "
        << path.string() << "\n";
    return 1;
  }

  out << "Rules file " << path.string() << " is valid: " << loaded.file.rules.size()
      << (loaded.file.rules.size() == 1 ? " Rule" : " Rules") << "\n";
  for (const auto& source : loaded.file.sources) out << "Source folder: " << source.string() << "\n";
  return 0;
}

}  // namespace

int run_cli(std::span<const std::string> args, std::ostream& out, std::ostream& err) {
  CLI::App app{"Stowaway: sorts your files by your rules, and remembers every move.", "stowaway"};
  app.set_version_flag("--version", std::string("stowaway ") + STOWAWAY_VERSION);

  int status = 0;
  const std::filesystem::path home = home_folder();
  CLI::App* rules = app.add_subcommand("rules", "Work with the rules file");
  rules->require_subcommand(1);
  rules->add_subcommand("check", "Check the rules file for mistakes")->callback([&] {
    status = rules_check(home, out, err);
  });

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
  return status;
}

}  // namespace stowaway
