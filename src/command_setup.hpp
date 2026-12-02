#pragma once
#include <filesystem>
#include <iosfwd>
#include <memory>
#include <optional>

#include "database.hpp"
#include "filesystem.hpp"
#include "lock.hpp"
#include "planner.hpp"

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

// Recovery, first thing after the Lock and the database: settles every Run that stopped part way before the command
// starts anything new, and prints what it found (nothing when there was nothing to settle). Returns false after
// printing why when the record could not be written, and the command must then stop without changing anything.
// Sets needs_review when it flagged a Move as needing review.
bool recover_first(Filesystem& filesystem, Database& database, const std::filesystem::path& home, std::ostream& out,
                   std::ostream& err, bool& needs_review);

// Tells the Planner every path of a needs-review Move not yet resolved, so a file there is left alone as "needs
// review" until a person resolves it. Called after recovery, so a Move it just flagged is held in the same Run.
// Throws DatabaseError if the record cannot be read.
void hold_files_needing_review(Database& database, Planner& planner);

}  // namespace foldaway
