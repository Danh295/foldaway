#pragma once
#include <filesystem>
#include <iosfwd>
#include <string>

#include "config.hpp"
#include "filesystem.hpp"

namespace foldaway {

// `foldaway fix <file>` (ticket 14): moves one file where the user says, as a Run of kind fix with a Receipt, and may
// add a Learned rule. It works on a file foldaway moved (still where foldaway put it) and on one directly inside a
// Source folder, and refuses any other, recording nothing. rules are the hand-written Rules (foldaway's own data
// folder already left out of the Source folders). Asks on out and reads answers from in; the caller has checked
// that a terminal answers (prompt.hpp). Works through filesystem, the command Filesystem (command_filesystem in
// hooks.hpp). Returns the exit status.
int fix_command(const std::filesystem::path& home, const RulesFile& rules, const std::string& file,
                Filesystem& filesystem, std::istream& in, std::ostream& out, std::ostream& err);

}  // namespace foldaway
