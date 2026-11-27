#include "cli.hpp"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "clock.hpp"
#include "config.hpp"
#include "database.hpp"
#include "filesystem.hpp"
#include "lock.hpp"
#include "mover.hpp"
#include "paths.hpp"
#include "planner.hpp"
#include "version.hpp"

namespace foldaway {
namespace {

// "1 file", "2 files".
std::string count(std::size_t n, const std::string& one, const std::string& many) {
  return std::to_string(n) + " " + (n == 1 ? one : many);
}

enum class IfMissing { create_default, use_default_in_memory, refuse };

// Loads the rules file. When there is none, `rules check` creates the default one (first use), while read-only
// commands such as a dry run use the default Rules in memory and write nothing. Prints every problem and returns
// nothing if the rules cannot be used.
std::optional<LoadResult> load_rules(const std::filesystem::path& home, IfMissing if_missing, std::ostream& out,
                                     std::ostream& err) {
  const std::filesystem::path path = rules_file_path(home);
  LoadResult loaded;
  std::error_code ec;
  // Not following links: a rules file that is a broken link is a broken rules file, not a missing one.
  const bool missing = std::filesystem::symlink_status(path, ec).type() == std::filesystem::file_type::not_found;
  if (missing && if_missing == IfMissing::refuse) {
    // Files are moved only by Rules the user has a file for, never by defaults they have not seen.
    err << "No rules file yet at " << path.string()
        << ". Run \"foldaway rules check\" to create the default one, and \"foldaway run --dry-run\" to see what "
           "it would move.\n";
    return std::nullopt;
  }
  if (missing && if_missing == IfMissing::use_default_in_memory) {
    // A notice about the setup, not part of the result, so on stderr: stdout holds only the Plan or the list.
    err << "No rules file yet at " << path.string()
        << "; using the default Rules. Run \"foldaway rules check\" to create it.\n";
    loaded = load_rules_text(default_rules_text(), "default rules", home);
  } else {
    if (if_missing == IfMissing::create_default) {
      try {
        if (ensure_default_rules_file(path)) out << "Created a default rules file at " << path.string() << "\n";
      } catch (const std::system_error& e) {
        err << e.what() << "\n";
        return std::nullopt;
      }
    }
    loaded = load_rules_file(path, home);
  }
  if (!loaded.ok()) {
    for (const Problem& p : loaded.problems) {
      err << path.string();
      if (p.line > 0) err << ":" << p.line;
      err << ": ";
      if (!p.rule_name.empty()) err << "Rule \"" << p.rule_name << "\": ";
      err << p.message << "\n";
    }
    err << count(loaded.problems.size(), "problem", "problems") << " found in " << path.string() << "\n";
    return std::nullopt;
  }
  return loaded;
}

// `rules check`: make sure a rules file exists, then report whether it is valid. Returns the exit status.
int rules_check(const std::filesystem::path& home, std::ostream& out, std::ostream& err) {
  std::optional<LoadResult> loaded = load_rules(home, IfMissing::create_default, out, err);
  if (!loaded) return 1;
  out << "Rules file " << rules_file_path(home).string() << " is valid: "
      << count(loaded->file.rules.size(), "Rule", "Rules") << "\n";
  for (const auto& source : loaded->file.sources) out << "Source folder: " << source.string() << "\n";
  return 0;
}

// The readiness check's wait. Only in a build with test hooks (the CMake option FOLDAWAY_TEST_HOOKS),
// FOLDAWAY_TEST_SETTLE_SECONDS (a whole number up to 60) replaces it so the test harness need not wait seconds on
// every call; anything else in it is ignored. A Release build such as Homebrew's never reads it.
std::chrono::seconds settle_wait() {
#ifndef FOLDAWAY_TEST_HOOKS
  return Planner::kSettleWait;
#else
  const char* text = std::getenv("FOLDAWAY_TEST_SETTLE_SECONDS");
  if (!text) return Planner::kSettleWait;
  const std::string_view value(text);
  unsigned seconds = 0;
  const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), seconds);
  if (error != std::errc() || end != value.data() + value.size() || value.empty() || seconds > 60) {
    return Planner::kSettleWait;
  }
  return std::chrono::seconds(seconds);
#endif
}

// Prints each Source folder that could not be read. Returns true if there were any.
bool report_source_problems(const Plan& plan, const std::filesystem::path& home, std::ostream& err) {
  for (const SourceProblem& p : plan.problems) {
    err << "Source folder " << display_path(p.folder, home) << " cannot be read: " << p.error.message() << "\n";
  }
  return !plan.problems.empty();
}

// `run --dry-run`: print the Plan. Changes no file and records nothing; a dry run is not a Run.
int dry_run(const std::filesystem::path& home, std::ostream& out, std::ostream& err) {
  std::optional<LoadResult> loaded = load_rules(home, IfMissing::use_default_in_memory, out, err);
  if (!loaded) return 1;
  RealFilesystem filesystem;
  SystemClock clock;
  const Plan plan = Planner(filesystem, clock, settle_wait()).plan(loaded->file);

  out << "Dry run: nothing is moved and nothing is recorded.\n";
  std::size_t moving = 0;
  const std::filesystem::path* heading = nullptr;
  for (const Decision& d : plan.decisions) {
    if (!heading || *heading != d.source_folder) {
      heading = &d.source_folder;
      out << "Source folder " << display_path(d.source_folder, home) << "\n";
    }
    out << "  " << d.source.filename().string();
    if (d.moves()) {
      ++moving;
      out << " -> " << display_path(d.destination, home) << " (Rule \"" << d.rule_name << "\")\n";
    } else {
      out << ": left alone, " << describe(*d.skip);
      if (!d.detail.empty()) out << " (" << d.detail << ")";
      if (!d.rule_name.empty()) out << " (Rule \"" << d.rule_name << "\")";
      out << "\n";
    }
  }
  out << count(moving, "file", "files") << " would move; "
      << count(plan.decisions.size() - moving, "item", "items") << " left alone.\n";
  return report_source_problems(plan, home, err) ? 1 : 0;
}

// `run`: carry out the Plan. Never asks a question. Holds the Lock from before planning until the last Move is
// recorded, so two file-changing commands never overlap.
int real_run(const std::filesystem::path& home, std::ostream& out, std::ostream& err) {
  std::optional<LoadResult> loaded = load_rules(home, IfMissing::refuse, out, err);
  if (!loaded) return 1;

  std::error_code error;
  std::filesystem::create_directories(data_folder(home), error);
  if (error) {
    err << "Cannot make the folder " << display_path(data_folder(home), home) << ": " << error.message() << "\n";
    return 1;
  }
  std::optional<Lock> lock;
  try {
    lock = Lock::try_take(lock_file_path(home));
  } catch (const std::system_error& e) {
    err << e.what() << "\n";
    return 1;
  }
  if (!lock) {
    err << "Another foldaway command is changing files right now. Try again when it has finished.\n";
    return 1;
  }

  try {
    Database database(database_file_path(home));
    RealFilesystem filesystem;
    SystemClock clock;
    const Planner planner(filesystem, clock, settle_wait());
    const Plan plan = planner.plan(loaded->file);
    const RunOutcome outcome = Mover(filesystem, clock, planner, database).carry_out(plan, loaded->file);

    for (const MoveOutcome& m : outcome.moves) {
      out << "  " << m.decision->source.filename().string();
      if (m.moved()) {
        out << " -> " << display_path(m.destination, home) << " (Rule \"" << m.decision->rule_name << "\")\n";
      } else {
        out << ": left alone, " << describe(*m.skip);
        if (!m.detail.empty()) out << " (" << m.detail << ")";
        out << " (Rule \"" << m.decision->rule_name << "\")\n";
      }
    }
    const std::size_t moved = outcome.moved_count();
    const std::size_t left = plan.decisions.size() - moved;
    if (moved == 0) {
      out << "Nothing moved";
    } else {
      out << "Moved " << count(moved, "file", "files");
    }
    if (left > 0) out << "; " << count(left, "item", "items") << " left alone";
    out << ".\n";
    return report_source_problems(plan, home, err) ? 1 : 0;
  } catch (const DatabaseError& e) {
    err << "foldaway: " << e.what() << "\n";
    return 1;
  }
}

// `unsorted`: list the Unsorted files, the plain files no Rule matches. Folders and links are not files to sort,
// so they are not listed. Reads only.
int unsorted(const std::filesystem::path& home, std::ostream& out, std::ostream& err) {
  std::optional<LoadResult> loaded = load_rules(home, IfMissing::use_default_in_memory, out, err);
  if (!loaded) return 1;
  RealFilesystem filesystem;
  SystemClock clock;
  // Only which Rule matches matters here, so the Plan skips dates, destinations and the readiness wait.
  const Plan plan = Planner(filesystem, clock).plan(loaded->file, PlanDepth::match_only);

  std::size_t found = 0;
  for (const Decision& d : plan.decisions) {
    if (d.skip != SkipReason::no_matching_rule) continue;
    ++found;
    out << display_path(d.source, home) << "\n";
  }
  out << "No Rule matches " << count(found, "file", "files") << ".\n";
  return report_source_problems(plan, home, err) ? 1 : 0;
}

}  // namespace

int run_cli(std::span<const std::string> args, std::ostream& out, std::ostream& err) {
  CLI::App app{"Foldaway: sorts your files by your rules, and remembers every move.", "foldaway"};
  app.set_version_flag("--version", std::string("foldaway ") + FOLDAWAY_VERSION);

  app.require_subcommand(0, 1);  // one command per call, so a later command's status cannot hide an earlier failure

  int status = 0;
  const std::filesystem::path home = home_folder();
  CLI::App* rules = app.add_subcommand("rules", "Work with the rules file");
  rules->require_subcommand(1);
  rules->add_subcommand("check", "Check the rules file for mistakes")->callback([&] {
    status = rules_check(home, out, err);
  });

  bool dry = false;
  CLI::App* run = app.add_subcommand("run", "Tidy the Source folders now");
  run->add_flag("--dry-run", dry, "Print the Plan and change nothing");
  run->callback([&] {
    status = dry ? dry_run(home, out, err) : real_run(home, out, err);
  });

  app.add_subcommand("unsorted", "List files no Rule matches")->callback([&] {
    status = unsorted(home, out, err);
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

}  // namespace foldaway
