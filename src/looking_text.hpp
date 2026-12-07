#pragma once
#include <filesystem>
#include <iosfwd>
#include <string>
#include <vector>

#include "looking.hpp"

namespace foldaway {

// The CLI adapter's text for the Looking reports (looking.hpp): each prints its report on out, exactly as the command
// printed it before reports, and decides nothing. Text a user or the disk controls is escaped here, once. The exit
// status is the CLI's (cli.cpp, look).

// `status`: the timer, the rules file (only when there is none), the last Run, the last error, what needs review and
// the Backlog cutoff (only when there is one), in that order.
void print_status(const StatusReport& report, const std::filesystem::path& home, std::ostream& out);

// `log [--full]`: each Receipt, newest first, a blank line between them; or that there are none.
void print_log(const LogReport& report, const std::filesystem::path& home, bool full, std::ostream& out);

// `rules learned`: one line per Learned rule with its number, then how to turn one off; or that there are none.
void print_learned_rules(const LearnedRulesReport& report, const std::filesystem::path& home, std::ostream& out);

// The dry run, `why` and `unsorted` print on out and err: err gets the preview's warning, Source folders that could
// not be read and (for `why`) its own messages, in today's order. The leave-out notices are the CLI's
// (print_rules_notices), printed before these.

// `run --dry-run`: the Plan under each Source folder read, the count, then the folders that could not be read on err.
void print_dry_run(const DryRunReport& report, const std::filesystem::path& home, std::ostream& out,
                   std::ostream& err);

// `unsorted`: each Unsorted file (shortened with "~" and escaped: the list is for people, not scripts), the count,
// then the folders that could not be read on err.
void print_unsorted(const UnsortedReport& report, const std::filesystem::path& home, std::ostream& out,
                    std::ostream& err);

// `why`: every story (oldest Move first in each), then each matching item under its Source folder, on out; on err the
// preview's warning, that what foldaway moved cannot be read, the folders that could not be read, and when nothing was
// found, why: no record of moving target, or the record cannot be read to tell.
void print_why(const WhyReport& report, const std::filesystem::path& home, const std::string& target,
               std::ostream& out, std::ostream& err);

// One item the Plan or the Mover left alone, with its reason, any detail and any Rule (the dry run's and `run`'s).
void print_left_alone(const std::filesystem::path& source, SkipReason reason, const std::string& detail,
                      const std::string& rule_name, std::ostream& out);

// Each Source folder that could not be read, one line each on err.
void print_source_problems(const std::vector<SourceProblem>& problems, const std::filesystem::path& home,
                           std::ostream& err);

}  // namespace foldaway
