// The locked Session, in-process: what opening makes, the Lock, and Recovery first.
#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <variant>
#include <vector>

#include "database.hpp"
#include "db_reader.hpp"
#include "lock.hpp"

#include "session.hpp"
#include "session_fixture.hpp"

namespace {
namespace fs = std::filesystem;
using foldaway::LockedSession;
using session_fixture::World;

TEST(LockedSession, OpenOnlyIfARecordExistsWithNoneMakesNothingAndSaysSo) {
  World world;

  auto opened = LockedSession::open(world.home.root(), LockedSession::IfNoRecord::open_only_if_exists,
                                    LockedSession::WhenHeld::refuse, world.filesystem, world.clock);

  ASSERT_TRUE(std::holds_alternative<LockedSession::NotOpened>(opened));
  EXPECT_EQ(std::get<LockedSession::NotOpened>(opened), LockedSession::NotOpened::no_record);
  EXPECT_FALSE(fs::exists(world.home.data_folder()));
}

std::variant<LockedSession, LockedSession::NotOpened> open(World& world, LockedSession::IfNoRecord if_no_record,
                                                           LockedSession::WhenHeld when_held) {
  return LockedSession::open(world.home.root(), if_no_record, when_held, world.filesystem, world.clock);
}

TEST(LockedSession, CreateMakesTheDataFolderAndTheDatabase) {
  World world;

  auto opened = open(world, LockedSession::IfNoRecord::create, LockedSession::WhenHeld::refuse);

  ASSERT_TRUE(std::holds_alternative<LockedSession>(opened));
  EXPECT_TRUE(fs::exists(world.home.database_path()));
  EXPECT_TRUE(std::get<LockedSession>(opened).recovery().empty());
}

TEST(LockedSession, ALockHeldElsewhereGivesUpQuietlyWhenAsked) {
  World world;
  fs::create_directories(world.home.data_folder());
  std::optional<foldaway::Lock> held = foldaway::Lock::try_take(world.home.lock_path());
  ASSERT_TRUE(held);

  auto opened = open(world, LockedSession::IfNoRecord::create, LockedSession::WhenHeld::give_up_quietly);

  ASSERT_TRUE(std::holds_alternative<LockedSession::NotOpened>(opened));
  EXPECT_EQ(std::get<LockedSession::NotOpened>(opened), LockedSession::NotOpened::held);
  EXPECT_FALSE(fs::exists(world.home.database_path()));  // nothing opened behind a held Lock
}

TEST(LockedSession, ALockHeldElsewhereIsAnErrorUnlessAskedToGiveUpQuietly) {
  World world;
  fs::create_directories(world.home.data_folder());
  std::optional<foldaway::Lock> held = foldaway::Lock::try_take(world.home.lock_path());
  ASSERT_TRUE(held);

  try {
    open(world, LockedSession::IfNoRecord::create, LockedSession::WhenHeld::refuse);
    FAIL() << "expected SessionError";
  } catch (const foldaway::SessionError& e) {
    EXPECT_EQ(e.kind(), foldaway::SessionError::Kind::lock_held);
  }
}

TEST(LockedSession, HoldsTheLockUntilItEnds) {
  World world;
  {
    auto opened = open(world, LockedSession::IfNoRecord::create, LockedSession::WhenHeld::refuse);
    ASSERT_TRUE(std::holds_alternative<LockedSession>(opened));
    EXPECT_FALSE(foldaway::Lock::try_take(world.home.lock_path()));
  }
  EXPECT_TRUE(foldaway::Lock::try_take(world.home.lock_path()));
}

TEST(LockedSession, ALockFileThatCannotBeOpenedIsAnError) {
  World world;
  fs::create_directories(world.home.lock_path());  // a folder where the lock file goes

  try {
    open(world, LockedSession::IfNoRecord::create, LockedSession::WhenHeld::give_up_quietly);
    FAIL() << "expected SessionError";
  } catch (const foldaway::SessionError& e) {
    EXPECT_EQ(e.kind(), foldaway::SessionError::Kind::cannot_open_lock);
  }
}

TEST(LockedSession, RecoveryRunsFirstAndItsOutcomeIsAValue) {
  World world;
  // A Run that stopped part way: one Move saved as planned, its file never moved.
  const fs::path file = world.home.downloads() / "report.pdf";
  std::ofstream(file) << "hello";
  const fs::path destination = world.home.root() / "Sorted" / "report.pdf";
  std::int64_t run = 0;
  {
    fs::create_directories(world.home.data_folder());
    foldaway::Database database(world.home.database_path());
    std::vector<std::int64_t> ids;
    run = database.start_run(foldaway::RunKind::sort, std::chrono::system_clock::now(),
                             {{.original = file, .destination = destination, .rule_name = "PDFs", .rule_frozen = "",
                               .identity = *world.filesystem.file_state(file), .reverses = std::nullopt,
                               .put_back = std::nullopt, .fixes = std::nullopt}},
                             ids);
  }

  auto opened = open(world, LockedSession::IfNoRecord::open_only_if_exists, LockedSession::WhenHeld::refuse);

  ASSERT_TRUE(std::holds_alternative<LockedSession>(opened));
  const foldaway::RecoveryOutcome& found = std::get<LockedSession>(opened).recovery();
  ASSERT_EQ(found.moves.size(), 1u);
  EXPECT_EQ(found.moves[0].run_id, run);
  EXPECT_EQ(found.moves[0].found, foldaway::RecoveredMove::Found::not_moved);
  EXPECT_FALSE(found.any_needs_review());
  EXPECT_EQ(harness::query(world.home.database_path(), "SELECT state FROM moves").at(0).at("state"), "failed");
}

TEST(LockedSession, OpenOnlyIfARecordExistsTakesNoLockWhenThereIsNone) {
  World world;
  fs::create_directories(world.home.data_folder());
  std::optional<foldaway::Lock> held = foldaway::Lock::try_take(world.home.lock_path());
  ASSERT_TRUE(held);

  // No error for the held Lock: with no Record the Lock is never tried.
  auto opened = open(world, LockedSession::IfNoRecord::open_only_if_exists, LockedSession::WhenHeld::refuse);

  ASSERT_TRUE(std::holds_alternative<LockedSession::NotOpened>(opened));
  EXPECT_EQ(std::get<LockedSession::NotOpened>(opened), LockedSession::NotOpened::no_record);
}

}  // namespace
