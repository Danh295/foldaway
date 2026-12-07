#pragma once
#include <filesystem>
#include <iosfwd>

#include "record_edits.hpp"

namespace foldaway {

// The CLI adapter's text for the Record-edit reports (record_edits.hpp): each prints its report exactly as the command
// printed it before reports, and decides nothing. What went wrong (no such Move or Learned rule, a Move that does not
// need review) is said on err; what was done on out. Text a user or the disk controls is escaped here, once. The exit
// status is the CLI's (cli.cpp, edit).

// `review resolve`: that there is no such Move, that it does not need review (and why, if it is still planned), that
// it was already resolved, or that it is resolved now and what that means for undo.
void print_review_resolve(const ReviewResolveReport& report, const std::filesystem::path& home, std::ostream& out,
                          std::ostream& err);

// `rules learned on/off`: that there is no such Learned rule, or the rule as it is now and any it turned off.
void print_learned_switch(const LearnedSwitchReport& report, const std::filesystem::path& home, std::ostream& out,
                          std::ostream& err);

}  // namespace foldaway
