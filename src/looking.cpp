#include "looking.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

#include "paths.hpp"
#include "session.hpp"

namespace foldaway::looking {
namespace {

// Opens an unlocked Session and asks its Record, or gives back what an empty Record holds when there is no Record yet.
// Turns both ways the Record can fail to be read (opening, a read after opening) into RecordUnreadable, with the
// same raw words.
template <typename Read>
auto read_record(const std::filesystem::path& home, Read read) -> decltype(read(std::declval<const Record&>())) {
  try {
    const std::optional<UnlockedSession> session = UnlockedSession::open(home);
    if (!session) return {};
    return read(session->record());
  } catch (const SessionError& e) {
    throw RecordUnreadable(e.what());
  } catch (const DatabaseError& e) {
    throw RecordUnreadable(e.what());
  }
}

// The rules file's path when there is none and the last error does not already say so.
std::optional<std::filesystem::path> missing_rules_file(const std::filesystem::path& home, const StatusFacts& facts) {
  std::filesystem::path path = rules_file_path(home);
  std::error_code error;
  if (std::filesystem::symlink_status(path, error).type() != std::filesystem::file_type::not_found) return {};
  if (facts.last_error) {
    for (const std::string& line : facts.last_error->lines) {
      if (line.starts_with("No rules file yet at ")) return {};
    }
  }
  return path;
}

}  // namespace

StatusReport status(const std::filesystem::path& home, const std::string& launchctl) {
  StatusReport report;
  report.record = read_record(home, [](const Record& record) { return record.status(); });
  report.no_rules_file = missing_rules_file(home, report.record);
  report.timer = service_state(launchctl);
  return report;
}

LogReport log(const std::filesystem::path& home) {
  return LogReport{read_record(home, [](const Record& record) { return record.receipts(); })};
}

LearnedRulesReport learned_rules(const std::filesystem::path& home) {
  return LearnedRulesReport{read_record(home, [](const Record& record) { return record.learned_rules(); })};
}

DryRunReport dry_run(const std::filesystem::path& home, Rules& rules, const Clock& clock, const Hooks& hooks) {
  DryRunReport report;
  const Filesystem& filesystem = UnlockedSession::filesystem();
  report.left_out = rules.leave_out_own_data_folder(filesystem);
  PreviewPlan preview = Planner::preview(home, rules, filesystem, clock, hooks, "the dry run");
  report.warning = std::move(preview.warning);
  report.plan = std::move(preview.plan);
  return report;
}

UnsortedReport unsorted(const std::filesystem::path& home, Rules& rules, const Clock& clock) {
  UnsortedReport report;
  const Filesystem& filesystem = UnlockedSession::filesystem();
  report.left_out = rules.leave_out_own_data_folder(filesystem);
  // A file a Learned rule matches is not unsorted.
  try {
    if (const std::optional<UnlockedSession> session = UnlockedSession::open(home)) {
      rules.add_learned_rules(session->record());
    }
  } catch (const SessionError& e) {
    report.learned_rules_unreadable = e.what();
  } catch (const DatabaseError& e) {
    report.learned_rules_unreadable = e.what();
  }
  Plan plan = Planner::match_only(rules.file(), filesystem, clock);
  for (const Decision& d : plan.decisions) {
    if (d.skip == SkipReason::no_matching_rule) report.files.push_back(d.source);
  }
  report.problems = std::move(plan.problems);
  return report;
}

}  // namespace foldaway::looking
