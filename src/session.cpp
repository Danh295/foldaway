#include "session.hpp"

#include <system_error>
#include <utility>

#include "paths.hpp"
#include "planner.hpp"

namespace foldaway {

std::variant<LockedSession, LockedSession::NotOpened> LockedSession::take(const std::filesystem::path& home,
                                                                          IfNoRecord if_no_record, WhenHeld when_held,
                                                                          Filesystem& filesystem, const Clock& clock) {
  std::error_code error;
  if (if_no_record == IfNoRecord::create) {
    std::filesystem::create_directories(data_folder(home), error);
    if (error) throw SessionError(SessionError::Kind::cannot_make_folder, error.message());
  } else if (!std::filesystem::exists(database_file_path(home), error)) {
    // Checked before the Lock, whose file lives in the data folder: with no database there is no Record, and taking
    // the Lock would make its file.
    return NotOpened::no_record;
  }
  std::optional<Lock> lock;
  try {
    lock = Lock::try_take(lock_file_path(home));
  } catch (const std::system_error& e) {
    throw SessionError(SessionError::Kind::cannot_open_lock, e.what());
  }
  if (!lock) {
    if (when_held == WhenHeld::give_up_quietly) return NotOpened::held;
    throw SessionError(SessionError::Kind::lock_held, "another foldaway command holds the Lock");
  }
  return LockedSession(home, if_no_record, std::move(*lock), filesystem, clock);
}

bool LockedSession::open_record() {
  try {
    if (if_no_record_ == IfNoRecord::create) {
      database_ = std::make_unique<Database>(database_file_path(home_));
    } else {
      database_ = Database::open_existing(database_file_path(home_));
    }
  } catch (const DatabaseError& e) {
    throw SessionError(SessionError::Kind::cannot_open_database, e.what());
  }
  return database_ != nullptr;
}

const RecoveryOutcome& LockedSession::recover() {
  // Recovery needs no Planner, but the Mover is made with one until ticket 29.
  const Planner planner(*filesystem_, *clock_);
  try {
    recovery_ = mover(planner).recover();
  } catch (const DatabaseError& e) {
    throw SessionError(SessionError::Kind::cannot_save_recovery, e.what());
  }
  return recovery_;
}

std::variant<LockedSession, LockedSession::NotOpened> LockedSession::open(const std::filesystem::path& home,
                                                                          IfNoRecord if_no_record, WhenHeld when_held,
                                                                          Filesystem& filesystem, const Clock& clock) {
  auto taken = take(home, if_no_record, when_held, filesystem, clock);
  auto* session = std::get_if<LockedSession>(&taken);
  if (!session) return taken;
  if (!session->open_record()) return NotOpened::no_record;
  session->recover();
  return taken;
}

std::optional<UnlockedSession> UnlockedSession::open(const std::filesystem::path& home) {
  std::unique_ptr<Database> database;
  try {
    database = Database::open_existing(database_file_path(home));
  } catch (const DatabaseError& e) {
    throw SessionError(SessionError::Kind::cannot_open_database, e.what());
  }
  if (!database) return std::nullopt;
  return UnlockedSession(std::move(database));
}

const Filesystem& UnlockedSession::filesystem() {
  static const RealFilesystem disk;  // holds no state
  return disk;
}

}  // namespace foldaway
