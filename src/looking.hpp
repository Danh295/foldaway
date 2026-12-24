#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "clock.hpp"
#include "journal.hpp"
#include "hooks.hpp"
#include "planner.hpp"
#include "record.hpp"
#include "rules.hpp"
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

// RecordUnreadable (record.hpp) is the error every Looking command throws.

// `status`: whether foldaway is working.
struct StatusReport {
  bool has_record = false;  // whether there is a Record yet (setup or a first Run makes it)
  ServiceState timer = ServiceState::unknown;  // whether the background service is loaded, best effort
  // The rules file's path when there is none, worked out from the disk each time (before setup a timer Run saves
  // nothing, and the file may have gone since the last Run). Left out when the last error already says so, so the
  // fact is said once.
  std::optional<std::filesystem::path> no_rules_file;
  StatusFacts record;  // the last Run, last error, Moves needing review and Backlog cutoff
};

// `log`: every Receipt, newest first (empty: no Run has moved a file). Each Receipt's groups come in Rule order: the
// rules file's Rules in the order written there, then the Learned rules by number, then any Rule no longer in either
// (a rules file that is missing or cannot be used counts as holding none), in the order its first Move was planned.
struct LogReport {
  std::vector<ReceiptFacts> receipts;
};

// `rules learned` (the list): every Learned rule, by number.
struct LearnedRulesReport {
  std::vector<LearnedRule> rules;
};

// The dry run, `why` and `unsorted` plan with the unlocked Session's Filesystem (the real disk) and the Clock passed
// in, and take Rules the CLI has already read and checked usable (ticket 33 may fold the read in). For them the Record
// is optional: one that cannot be read is a warning in the report and the command goes on without it, so they never
// throw RecordUnreadable. A Source folder that could not be read is a report fact (the Plan's problems).

// `run --dry-run`: the Plan a Run would make now. Changes no file and records nothing.
struct DryRunReport {
  std::vector<RulesNotice> left_out;    // a Source folder left out because it is foldaway's own data folder
  std::optional<std::string> warning;   // raw, whole sentence: the Record could not be read, so holds are not shown
  Plan plan;                            // its decisions under the folders read, and the folders that could not be read
};

// `unsorted`: the Unsorted files, the plain files no Rule (nor Learned rule) matches.
struct UnsortedReport {
  std::vector<RulesNotice> left_out;
  // Raw database words when the Learned rules could not be read, so the list leaves them out.
  std::optional<std::string> learned_rules_unreadable;
  std::vector<std::filesystem::path> files;           // in Plan order
  std::vector<SourceProblem> problems;                // Source folders that could not be read
};

// One item in a Source folder that matches what `why` was asked about, with what a fresh Plan says about it.
struct WhyItem {
  Decision decision;
  // The Learned rule that matched it, when its destination cannot be used at all: every Run leaves such files alone
  // and says no more than the Skip reason, so `why` explains it.
  std::optional<LearnedRule> stuck_learned_rule;
};

// `why <path or name>`: every story of Moves that touched the file, and each matching item now in a Source folder.
struct WhyReport {
  std::vector<RulesNotice> left_out;
  std::optional<std::string> warning;              // the preview's, as for the dry run
  std::optional<std::string> history_unreadable;   // raw database words: what foldaway moved could not be read
  std::vector<FileStory> stories;                  // newest story first
  std::vector<WhyItem> items;                      // in Plan order
  std::vector<SourceProblem> problems;             // Source folders that could not be read (they may hold the file)

  // Whether anything was found: a story or an item.
  bool found() const { return !stories.empty() || !items.empty(); }
};

namespace looking {

// rules gains the Learned rules (when the Record can be read). hooks gives the readiness wait.
DryRunReport dry_run(const std::filesystem::path& home, Rules& rules, const Clock& clock, const Hooks& hooks);

// Only which Rule matches matters, so the Plan skips dates, destinations and the readiness wait; folders and links are
// not files to sort, so they are not listed. rules gains the Learned rules (when the Record can be read).
UnsortedReport unsorted(const std::filesystem::path& home, Rules& rules, const Clock& clock);

// target is a path when it holds a "/" ("~/" is expanded, a relative path is taken from the working directory), and
// otherwise a bare name, which matches any Move or Source folder item with that name. Both compare names as a Mac
// disk does (letter case and accents folded). A fix chain (a file foldaway moved, then `fix` moved again) is one
// story, found by any of its paths. The Plan is made as the dry run's (rules gains the Learned rules); the Record is
// opened again for the stories, so each read can fail on its own.
WhyReport why(const std::filesystem::path& home, Rules& rules, const std::string& target, const Clock& clock,
              const Hooks& hooks);

// The Record is read first, then the rules file, then the timer (launchctl is the program asked; service_check.hpp).
// Throws RecordUnreadable.
StatusReport status(const std::filesystem::path& home, const std::string& launchctl);

// Throws RecordUnreadable.
LogReport log(const std::filesystem::path& home);

// Throws RecordUnreadable.
LearnedRulesReport learned_rules(const std::filesystem::path& home);

}  // namespace looking
}  // namespace foldaway
