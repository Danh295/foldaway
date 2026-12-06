// The unlocked Session, in-process: it never makes the data folder or the database, and it tells "no Record yet"
// apart from "the Record cannot be read".
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <optional>

#include "database.hpp"
#include "db_reader.hpp"

#include "session.hpp"
#include "session_fixture.hpp"

namespace {
namespace fs = std::filesystem;
using foldaway::UnlockedSession;
using session_fixture::World;

TEST(UnlockedSession, WithNoDataFolderThereIsNoRecordAndNothingIsMade) {
  World world;

  const std::optional<UnlockedSession> session = UnlockedSession::open(world.home.root());

  EXPECT_FALSE(session);
  EXPECT_FALSE(fs::exists(world.home.data_folder()));
}

TEST(UnlockedSession, WithADataFolderButNoDatabaseThereIsNoRecordAndNoDatabaseIsMade) {
  World world;
  fs::create_directories(world.home.data_folder());

  const std::optional<UnlockedSession> session = UnlockedSession::open(world.home.root());

  EXPECT_FALSE(session);
  EXPECT_FALSE(fs::exists(world.home.database_path()));
}

TEST(UnlockedSession, ADatabaseThatCannotBeReadIsReportedAsSuch) {
  World world;
  fs::create_directories(world.home.data_folder());
  std::ofstream(world.home.database_path()) << "this is not a database, but it is long enough to look like one....";

  try {
    UnlockedSession::open(world.home.root());
    FAIL() << "expected SessionError";
  } catch (const foldaway::SessionError& e) {
    EXPECT_EQ(e.kind(), foldaway::SessionError::Kind::cannot_open_database);
  }
}

TEST(UnlockedSession, ADatabaseFromANewerFoldawayIsReportedAsUnreadableAndLeftAsItIs) {
  World world;
  fs::create_directories(world.home.data_folder());
  harness::execute(world.home.database_path(), "PRAGMA user_version = 99");

  EXPECT_THROW(UnlockedSession::open(world.home.root()), foldaway::SessionError);
  EXPECT_EQ(harness::user_version(world.home.database_path()), 99);
}

TEST(UnlockedSession, OpeningBringsAnOlderDatabaseUpToDate) {
  World world;
  fs::create_directories(world.home.data_folder());
  // Version 1 as ticket 06 wrote it, with one Run in it.
  harness::execute(world.home.database_path(), R"sql(
CREATE TABLE runs (id INTEGER PRIMARY KEY, kind TEXT NOT NULL, state TEXT NOT NULL, started_at INTEGER NOT NULL,
                   finished_at INTEGER);
CREATE TABLE moves (id INTEGER PRIMARY KEY, run_id INTEGER NOT NULL REFERENCES runs(id),
                    original_path TEXT NOT NULL, destination_path TEXT NOT NULL, rule_name TEXT NOT NULL,
                    rule_frozen TEXT NOT NULL, disk INTEGER NOT NULL, inode INTEGER NOT NULL,
                    size_bytes INTEGER NOT NULL, modified_seconds INTEGER NOT NULL,
                    modified_nanoseconds INTEGER NOT NULL, state TEXT NOT NULL, reason TEXT,
                    planned_at INTEGER NOT NULL, done_at INTEGER, failed_at INTEGER);
INSERT INTO runs (kind, state, started_at, finished_at) VALUES ('sort', 'finished', 1, 2);
PRAGMA user_version = 1;
)sql");

  const std::optional<UnlockedSession> session = UnlockedSession::open(world.home.root());

  ASSERT_TRUE(session);
  EXPECT_EQ(harness::user_version(world.home.database_path()), foldaway::Database::schema_version());
  EXPECT_EQ(harness::query(world.home.database_path(), "SELECT * FROM runs").size(), 1u);
}

}  // namespace
