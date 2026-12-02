#pragma once
#include <filesystem>
#include <iosfwd>
#include <memory>
#include <optional>

#include "database.hpp"
#include "lock.hpp"

namespace foldaway {

// What every file-changing command (`run`, `undo`) does before it touches anything, said the same way by each.

// Takes the Lock, so two file-changing commands never overlap. Returns it, or nothing with status set to the exit
// status to return: 1 after printing why (the lock file could not be opened, or another command holds it), or 0 in
// silence when another command holds it and quiet_when_held is set (the timer tries again later).
std::optional<Lock> take_command_lock(const std::filesystem::path& home, bool quiet_when_held, std::ostream& err,
                                      int& status);

enum class IfNoDatabase { create, leave_missing };

// Opens the database. With leave_missing, a database that is not there yet gives an empty pointer and true, and
// nothing is made. Returns false after printing why when it cannot be opened (or was made by a newer foldaway).
bool open_command_database(const std::filesystem::path& home, IfNoDatabase if_missing,
                           std::unique_ptr<Database>& database, std::ostream& err);

}  // namespace foldaway
