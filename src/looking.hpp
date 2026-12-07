#pragma once
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "database.hpp"
#include "record.hpp"
#include "service_check.hpp"

namespace foldaway {

// Looking (spec-core-reshape.md, Command groups): the commands that only look. Each opens an unlocked Session (no
// Lock, no Recovery, never makes the data folder or the database; an older schema is still brought up to date on
// opening, as every command that opens the database does) and returns a report value.
//
// The pattern every command-group module follows (tickets 31 to 36 build on it):
// - A command takes plain inputs (the home folder, the facts the CLI parsed, a stand-in program a test hook names) and
//   returns a report: no output streams, no standard input, no exit status.
// - The command gathers every fact the report needs, including facts from the disk or the system (the rules file, the
//   timer), so the CLI's printer only renders.
// - A failure before anything is touched is an error the caller must handle (here RecordUnreadable); a failure after
//   some work is done is a field in the report.
// - The CLI adapter renders each report as today's exact text and works out the exit status from it.
// - Tests call the command in-process with tests/session_fixture.hpp and check report values; the exact text stays
//   proven by the binary tests.

// The Record is there but cannot be read (cannot be opened, is not a database, was made by a newer foldaway, or a
// read failed). what() is the detail, raw (the database's words), for the caller to word and escape. "No Record yet"
// is not this error: each report then holds what an empty Record holds.
class RecordUnreadable : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// `status`: whether foldaway is working.
struct StatusReport {
  ServiceState timer = ServiceState::unknown;  // whether the background service is loaded, best effort
  // The rules file's path when there is none, worked out from the disk each time (before setup a timer Run saves
  // nothing, and the file may have gone since the last Run). Left out when the last error already says so, so the
  // fact is said once.
  std::optional<std::filesystem::path> no_rules_file;
  StatusFacts record;  // the last Run, last error, Moves needing review and Backlog cutoff
};

// `log`: every Receipt, newest first (empty: no Run has moved a file).
struct LogReport {
  std::vector<ReceiptFacts> receipts;
};

// `rules learned` (the list): every Learned rule, by number.
struct LearnedRulesReport {
  std::vector<LearnedRule> rules;
};

namespace looking {

// The Record is read first, then the rules file, then the timer (launchctl is the program asked; service_check.hpp).
// Throws RecordUnreadable.
StatusReport status(const std::filesystem::path& home, const std::string& launchctl);

// Throws RecordUnreadable.
LogReport log(const std::filesystem::path& home);

// Throws RecordUnreadable.
LearnedRulesReport learned_rules(const std::filesystem::path& home);

}  // namespace looking
}  // namespace foldaway
