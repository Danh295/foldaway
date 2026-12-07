#pragma once
#include <filesystem>
#include <iosfwd>
#include <string>

#include "tidying_fix.hpp"

namespace foldaway {

// The CLI adapter's text for fix's reports (tidying_fix.hpp), exactly as `foldaway fix` printed it before reports. It
// decides nothing and asks nothing: the prompts and the exit status are the CLI's (cli.cpp). Text a user or the disk
// controls is escaped here, once.

// The look: on out, Recovery's outcome, then where the file is (when the questions may be asked); on err, why fix
// stops.
void print_fix_look(const FixLook& look, const std::filesystem::path& home, std::ostream& out, std::ostream& err);

// The folder typed (as typed): on err, why it cannot be used; on out, what a Rule already does with such files (when
// "from now on" is not offered for that reason).
void print_fix_folder(const FixFolder& folder, const std::string& typed, const FixLook& look,
                      const std::filesystem::path& home, std::ostream& out, std::ostream& err);

// The do call: on out, Recovery's outcome, what became of the file, the Learned rule and where the Receipt is; on err,
// why nothing was moved, a record that could not be saved, a Learned rule that could not be saved.
void print_fix(const FixReport& report, const FixLook& look, const std::filesystem::path& folder,
               const std::filesystem::path& home, std::ostream& out, std::ostream& err);

}  // namespace foldaway
