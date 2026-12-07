#pragma once
#include <filesystem>
#include <iosfwd>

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

}  // namespace foldaway
