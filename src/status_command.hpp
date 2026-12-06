#pragma once
#include <filesystem>
#include <iosfwd>
#include <string>

namespace foldaway {

// `status` (ticket 12): whether foldaway is working. Shows whether the background service is loaded (best effort),
// the last Run with its time and any Moves of it that failed, the last error with its time, and the Moves that need
// review. Only reads: takes no Lock (so it works while a Run is going), runs no recovery and never makes the
// database; the one write it can make is bringing an older database's schema up to date, as every command that opens
// it does. launchctl is the program asked about the service (service_check.hpp). Returns the exit status: 0, or 1
// when the database cannot be read.
int status_command(const std::filesystem::path& home, const std::string& launchctl, std::ostream& out,
                   std::ostream& err);

}  // namespace foldaway
