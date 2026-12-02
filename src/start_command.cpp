#include "start_command.hpp"

#include <algorithm>
#include <optional>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

#include "local_time.hpp"
#include "paths.hpp"
#include "printable.hpp"
#include "prompt.hpp"

namespace foldaway {
namespace {

// "1 file", "2 files".
std::string count(std::size_t n, const std::string& one, const std::string& many) {
  return std::to_string(n) + " " + (n == 1 ? one : many);
}

constexpr const char* kQuestion = "Tidy the Backlog?";

}  // namespace

void print_plan_summary(const Plan& plan, const std::filesystem::path& home, std::ostream& out) {
  out << "What foldaway would do now (a dry run: nothing has moved):\n";
  std::size_t next = 0;
  for (const std::filesystem::path& folder : plan.folders_read) {
    out << "Source folder " << display_path(folder, home) << "\n";
    // In order of first appearance: moves by destination folder and Rule, then items left alone by reason.
    std::vector<std::pair<std::pair<std::filesystem::path, std::string>, std::size_t>> moving;
    std::vector<std::pair<std::string, std::size_t>> left;
    for (; next < plan.decisions.size() && plan.decisions[next].source_folder == folder; ++next) {
      const Decision& d = plan.decisions[next];
      if (d.moves()) {
        const auto key = std::make_pair(d.destination.parent_path(), d.rule_name);
        auto it = std::find_if(moving.begin(), moving.end(), [&](const auto& m) { return m.first == key; });
        if (it == moving.end()) it = moving.insert(moving.end(), {key, 0});
        ++it->second;
      } else {
        const std::string reason = d.skip ? describe(*d.skip) : "not planned";
        auto it = std::find_if(left.begin(), left.end(), [&](const auto& l) { return l.first == reason; });
        if (it == left.end()) it = left.insert(left.end(), {reason, 0});
        ++it->second;
      }
    }
    if (moving.empty() && left.empty()) out << "  (empty)\n";
    for (const auto& [key, n] : moving) {
      out << "  " << count(n, "file", "files") << " -> " << display_path(key.first, home) << " (Rule \""
          << printable(key.second) << "\")\n";
    }
    for (const auto& [reason, n] : left) {
      out << "  " << count(n, "item", "items") << " left alone: " << reason << "\n";
    }
  }
}

void ask_backlog_at_start(Database& database, Database::Time planned_at, std::istream& in, std::ostream& out) {
  out << "The Backlog is the files already in your Source folders and idle now. foldaway can tidy them like any "
         "other file, or leave them alone for good. Files not idle yet, and files that arrive from now on, are tidied "
         "either way.\n";
  if (ask_yes_no(in, out, kQuestion)) {
    database.clear_backlog_cutoff();
    out << "The next Run tidies the Backlog: run \"foldaway run\" now, or let the timer do it once it is started.\n";
    return;
  }
  database.keep_backlog_cutoff(planned_at);
  out << "The Backlog is left alone for good: files already there and idle now are never moved. "
         "\"foldaway run --backlog\" asks again.\n";
}

void ask_backlog_again(Database& database, std::istream& in, std::ostream& out) {
  const std::optional<Database::Time> cutoff = database.backlog_cutoff();
  if (!cutoff) {
    out << "No Backlog is being left alone: every idle file is tidied.\n";
    return;
  }
  out << "The Backlog, the files that were already in your Source folders and idle on " << local_time(*cutoff)
      << ", is left alone for good. Yes tidies it in this Run; No keeps leaving it alone.\n";
  if (ask_yes_no(in, out, kQuestion)) {
    database.clear_backlog_cutoff();
    out << "The Backlog is now tidied like any other file.\n";
  } else {
    out << "The Backlog is still left alone.\n";
  }
}

void print_timer_advice(std::ostream& out) {
  out << "To tidy every 30 minutes, start the timer (foldaway never starts it for you):\n"
         "  brew services start foldaway\n"
         "macOS will ask once whether foldaway may use your Downloads folder. Allow it, or the timer cannot tidy "
         "Downloads (\"foldaway status\" then shows the error).\n";
}

}  // namespace foldaway
