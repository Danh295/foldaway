#pragma once
#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <optional>

#include "filesystem.hpp"

namespace foldaway {

// `undo [--run N]`: puts back the files of Run N, or of the most recent sort or fix Run that still has files to put
// back (never an undo Run, so a second `undo` reaches the Run before). Takes the Lock. Returns the exit status: 0
// when everything asked for went back (or there was nothing to do), 1 when anything was left where it is. Works
// through filesystem, the command Filesystem (command_filesystem in hooks.hpp).
int undo_command(const std::filesystem::path& home, std::optional<std::int64_t> run, Filesystem& filesystem,
                 std::ostream& out, std::ostream& err);

}  // namespace foldaway
