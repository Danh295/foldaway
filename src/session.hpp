#pragma once
#include <filesystem>
#include <memory>
#include <optional>
#include <stdexcept>
#include <variant>

#include "clock.hpp"
#include "database.hpp"
#include "filesystem.hpp"
#include "lock.hpp"
#include "mover.hpp"
#include "record.hpp"

namespace foldaway {

// A failure before anything was touched, from taking or opening a Session (locked or unlocked). The caller must handle
// it; what() is the detail, raw (the system's or the database's words), for the caller to word and escape.
class SessionError : public std::runtime_error {
 public:
  enum class Kind {
    cannot_make_folder,    // the data folder could not be made; what() is the system's words
    cannot_open_lock,      // the lock file could not be opened or locked; what() names it
    lock_held,             // another command holds the Lock, and the caller did not ask to give up quietly
    cannot_open_database,  // the database could not be opened (or was made by a newer foldaway)
    cannot_save_recovery,  // Recovery could not write the record; what was settled before stays settled
  };
  SessionError(Kind kind, const std::string& detail) : std::runtime_error(detail), kind_(kind) {}
  Kind kind() const { return kind_; }

 private:
  Kind kind_;
};

// A locked Session: the way the commands that change files (`run`, `start`, `undo`, `fix`) reach foldaway's Record.
// It holds the Lock for as long as it exists, so two such commands never overlap, and lets it go when it ends.
//
// It is opened in steps, in this order, because today's commands do a little between them (the timer Run reads its
// rules file and may save that as the last error before Recovery; `start` makes the rules file under the Lock before
// the database exists):
//   1. take: makes the data folder (or, for open-only-if-exists, finds there is no Record and makes nothing) and
//      takes the Lock;
//   2. open_record: opens the database, bringing an older schema up to date;
//   3. recover: Recovery (ADR 0001), before anything new is started.
// open does all three for the commands that need nothing in between.
//
// The Session, its Record and the Mover it makes are the only things that reach the database.
class LockedSession {
 public:
  // Whether opening makes the data folder and the database (`run`, `start`, `fix`'s second look), or opens them only
  // if a Record exists (`undo`, `fix`'s first look), making nothing at all otherwise, not even the data folder.
  enum class IfNoRecord { create, open_only_if_exists };
  // What to do when another command holds the Lock: give up quietly (the timer tries again later), or refuse with
  // SessionError lock_held.
  enum class WhenHeld { give_up_quietly, refuse };
  // Why no Session was made, when that is not an error: the Lock is held and the caller asked to give up quietly, or
  // there is no Record and the caller asked to open only if one exists.
  enum class NotOpened { held, no_record };

  // Step 1. Throws SessionError (cannot_make_folder, cannot_open_lock, lock_held). filesystem is the one Recovery and
  // the caller's Mover work through; filesystem and clock must outlive the Session.
  static std::variant<LockedSession, NotOpened> take(const std::filesystem::path& home, IfNoRecord if_no_record,
                                                     WhenHeld when_held, Filesystem& filesystem, const Clock& clock);

  // Step 2. Returns false, having made nothing, when opening only if a Record exists and there is none (the database
  // went away after take). Throws SessionError cannot_open_database.
  bool open_record();

  // Step 3: settles every Run that stopped part way and returns what it found. Call once, after open_record. Throws
  // SessionError cannot_save_recovery.
  const RecoveryOutcome& recover();

  // Steps 1 to 3. Returns the Session, with recovery() filled in, or why none was made. Throws SessionError.
  static std::variant<LockedSession, NotOpened> open(const std::filesystem::path& home, IfNoRecord if_no_record,
                                                     WhenHeld when_held, Filesystem& filesystem, const Clock& clock);

  // What Recovery found (empty until recover has run).
  const RecoveryOutcome& recovery() const { return recovery_; }

  Filesystem& filesystem() const { return *filesystem_; }
  const Clock& clock() const { return *clock_; }
  // The home folder the Session was opened for (foldaway's data folder is under it).
  const std::filesystem::path& home() const { return home_; }

  // foldaway's Record, once open_record has opened it.
  Record record() const { return Record(*database_); }

  // The Mover, working through the Session's Filesystem, Clock and database, once open_record has opened it. The only
  // way a command gets one, so the Lock is held while it works.
  Mover mover() const { return Mover(*filesystem_, *clock_, *database_); }

  // Temporary until ticket 36: `fix`'s first look lets the Lock go while the user answers but still reads the
  // database it opened (to see whether a Learned rule already sends the file's extension to the chosen folder).
  void let_lock_go() { lock_.reset(); }

 private:
  LockedSession(const std::filesystem::path& home, IfNoRecord if_no_record, Lock lock, Filesystem& filesystem,
                const Clock& clock)
      : home_(home), if_no_record_(if_no_record), lock_(std::move(lock)), filesystem_(&filesystem), clock_(&clock) {}

  std::filesystem::path home_;
  IfNoRecord if_no_record_;
  std::optional<Lock> lock_;
  Filesystem* filesystem_;
  const Clock* clock_;
  std::unique_ptr<Database> database_;
  RecoveryOutcome recovery_;
};

// An unlocked Session: the way the commands that only look (the dry run, `why`, `unsorted`, `status`, `log`, `rules
// learned`) and the Record edits (`review resolve`, `rules learned on/off`) reach foldaway's Record. It takes no Lock,
// runs no Recovery and never makes the data folder or the database. Opening still brings an older database's schema up
// to date, as every command that opens it does. It may make the Record edits (resolving a review, switching a Learned
// rule on or off), which take no Lock today.
class UnlockedSession {
 public:
  // Returns nothing when there is no Record yet (no database), having made nothing. Throws SessionError
  // cannot_open_database when there is one but it cannot be read (or was made by a newer foldaway); what() is the
  // database's words, raw.
  static std::optional<UnlockedSession> open(const std::filesystem::path& home);

  // The Filesystem the commands that only look plan with: always the real disk (the one test builds can steer reaches
  // only the commands that change files). Static, since a Looking command plans whether or not there is a Record.
  static const Filesystem& filesystem();

  // foldaway's Record: its reads and the Record edits only (record.hpp).
  UnlockedRecord record() const { return UnlockedRecord(*database_); }

 private:
  explicit UnlockedSession(std::unique_ptr<Database> database) : database_(std::move(database)) {}

  std::unique_ptr<Database> database_;
};

}  // namespace foldaway
