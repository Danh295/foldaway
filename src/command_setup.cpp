#include "command_setup.hpp"

#include <ostream>
#include <system_error>

#include "paths.hpp"
#include "printable.hpp"

namespace foldaway {

std::optional<Lock> take_command_lock(const std::filesystem::path& home, bool quiet_when_held, std::ostream& err,
                                      int& status) {
  std::optional<Lock> lock;
  try {
    lock = Lock::try_take(lock_file_path(home));
  } catch (const std::system_error& e) {
    err << printable(e.what()) << "\n";
    status = 1;
    return std::nullopt;
  }
  if (!lock) {
    status = quiet_when_held ? 0 : 1;
    if (!quiet_when_held) {
      err << "Another foldaway command is changing files right now. Try again when it has finished.\n";
    }
  }
  return lock;
}

bool open_command_database(const std::filesystem::path& home, IfNoDatabase if_missing,
                           std::unique_ptr<Database>& database, std::ostream& err) {
  try {
    if (if_missing == IfNoDatabase::create) {
      database = std::make_unique<Database>(database_file_path(home));
    } else {
      database = Database::open_existing(database_file_path(home));
    }
  } catch (const DatabaseError& e) {
    err << "foldaway: " << printable(e.what()) << "\n";
    return false;
  }
  return true;
}

}  // namespace foldaway
