// Tidying's undo, in-process: `undo` works in a locked Session in a temp home folder and returns an Undo report; these
// tests check the report's values and the disk. The exact text the CLI renders, and the exit statuses, are proven by
// the binary tests (undo_test, fix_test, recovery_test, review_test).
#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <variant>
#include <vector>

#include "database.hpp"
#include "filesystem.hpp"
#include "hooks.hpp"
#include "journal.hpp"
#include "lock.hpp"
#include "mover.hpp"
#include "session.hpp"
#include "session_fixture.hpp"
#include "tidying.hpp"

namespace {
namespace fs = std::filesystem;
using foldaway::UndoReport;
using session_fixture::World;

const char* kPdfRules = R"(
[[rule]]
name = "PDFs"
destination = "~/Sorted"
extensions = ["pdf"]
)";

// Makes a file that arrived and last changed 30 days ago, so it is idle.
void idle_file(const fs::path& path) {
  fs::create_directories(path.parent_path());
  std::ofstream(path) << "x";
  const auto long_ago = std::chrono::system_clock::now() - std::chrono::hours(24 * 30);
  harness::set_file_dates(path, long_ago, long_ago);
}

// A manual Run with the PDF rule, which moves every idle PDF in Downloads to ~/Sorted. Returns its Run number.
std::int64_t sort_pdfs(World& world) {
  world.home.write_rules(kPdfRules);
  foldaway::Hooks hooks;
  hooks.settle_wait = std::chrono::seconds(0);
  return foldaway::tidying::run(world.home.root(), false, world.filesystem, world.clock, hooks).run_id.value();
}

UndoReport undo(World& world, std::optional<std::int64_t> run = std::nullopt) {
  return foldaway::tidying::undo(world.home.root(), run, world.filesystem, world.clock);
}

TEST(TidyingUndo, WithNoRunAskedItPutsBackTheLatestRun) {
  World world;
  idle_file(world.home.downloads() / "report.pdf");
  const std::int64_t sorted = sort_pdfs(world);

  const UndoReport report = undo(world);

  EXPECT_EQ(report.ended, UndoReport::Ended::tried);
  EXPECT_EQ(report.undoing, sorted);
  ASSERT_EQ(report.moves.size(), 1u);
  EXPECT_TRUE(report.moves[0].done);
  EXPECT_EQ(report.moves[0].from, world.home.root() / "Sorted" / "report.pdf");
  EXPECT_EQ(report.moves[0].to, world.home.downloads() / "report.pdf");
  EXPECT_EQ(report.moved_back(), 1u);
  EXPECT_EQ(report.left(), 0u);
  EXPECT_TRUE(report.run_id.has_value());
  EXPECT_TRUE(report.record_error.empty());
  EXPECT_TRUE(fs::exists(world.home.downloads() / "report.pdf"));
}

TEST(TidyingUndo, RunNIsPutBackEvenWhenALaterRunHasFilesLeft) {
  World world;
  idle_file(world.home.downloads() / "first.pdf");
  const std::int64_t first = sort_pdfs(world);
  idle_file(world.home.downloads() / "second.pdf");
  sort_pdfs(world);

  const UndoReport report = undo(world, first);

  EXPECT_EQ(report.ended, UndoReport::Ended::tried);
  EXPECT_EQ(report.asked, first);
  EXPECT_EQ(report.undoing, first);
  EXPECT_EQ(report.moved_back(), 1u);
  EXPECT_TRUE(fs::exists(world.home.downloads() / "first.pdf"));
  EXPECT_TRUE(fs::exists(world.home.root() / "Sorted" / "second.pdf"));
}

TEST(TidyingUndo, ARunThatDoesNotExistIsNoSuchRun) {
  World world;
  idle_file(world.home.downloads() / "report.pdf");
  sort_pdfs(world);

  const UndoReport report = undo(world, 99);

  EXPECT_EQ(report.ended, UndoReport::Ended::no_such_run);
  EXPECT_EQ(report.asked, 99);
  EXPECT_TRUE(fs::exists(world.home.root() / "Sorted" / "report.pdf"));
}

TEST(TidyingUndo, AnUndoRunIsNotUndone) {
  World world;
  idle_file(world.home.downloads() / "report.pdf");
  sort_pdfs(world);
  const std::int64_t undo_run = undo(world).run_id.value();

  const UndoReport report = undo(world, undo_run);

  EXPECT_EQ(report.ended, UndoReport::Ended::is_an_undo);
  EXPECT_TRUE(fs::exists(world.home.downloads() / "report.pdf"));
}

TEST(TidyingUndo, ARunWithNothingLeftSaysSo) {
  World world;
  idle_file(world.home.downloads() / "report.pdf");
  const std::int64_t sorted = sort_pdfs(world);
  undo(world);

  const UndoReport report = undo(world, sorted);

  EXPECT_EQ(report.ended, UndoReport::Ended::nothing_left);
  EXPECT_EQ(report.undoing, sorted);
  EXPECT_FALSE(report.run_id.has_value());
}

TEST(TidyingUndo, OnceEveryRunIsBackThereIsNoRunLeftToUndo) {
  World world;
  idle_file(world.home.downloads() / "report.pdf");
  sort_pdfs(world);
  undo(world);

  const UndoReport report = undo(world);

  EXPECT_EQ(report.ended, UndoReport::Ended::no_such_run);
  EXPECT_FALSE(report.asked.has_value());
}

TEST(TidyingUndo, WithNoDatabaseThereIsNothingToUndoAndNothingIsMade) {
  World world;

  const UndoReport report = undo(world);

  EXPECT_EQ(report.ended, UndoReport::Ended::no_such_run);
  EXPECT_FALSE(fs::exists(world.home.data_folder()));
}

TEST(TidyingUndo, RecoveryRunsFirstAndItsOutcomeIsInTheReport) {
  World world;
  idle_file(world.home.downloads() / "report.pdf");
  sort_pdfs(world);
  {
    // A Run that stopped part way: its Move saved as planned, the file never moved.
    foldaway::Database database(world.home.database_path());
    foldaway::PlannedMove move;
    move.original = world.home.downloads() / "other.pdf";
    move.destination = world.home.root() / "Sorted" / "other.pdf";
    move.rule_name = "PDFs";
    idle_file(move.original);
    move.identity = foldaway::RealFilesystem().file_state(move.original).value();
    std::vector<std::int64_t> ids;
    database.start_run(foldaway::RunKind::sort, std::chrono::system_clock::now(), {move}, ids);
  }

  const UndoReport report = undo(world);

  ASSERT_EQ(report.recovery.moves.size(), 1u);
  EXPECT_EQ(report.recovery.moves[0].found, foldaway::RecoveredMove::Found::not_moved);
  EXPECT_EQ(report.ended, UndoReport::Ended::tried);
  EXPECT_TRUE(fs::exists(world.home.downloads() / "report.pdf"));
}

TEST(TidyingUndo, WithTheLockHeldTheSessionFailsAndNothingMoves) {
  World world;
  idle_file(world.home.downloads() / "report.pdf");
  sort_pdfs(world);
  std::optional<foldaway::Lock> held = foldaway::Lock::try_take(world.home.lock_path());
  ASSERT_TRUE(held);

  const UndoReport report = undo(world);

  EXPECT_EQ(report.ended, UndoReport::Ended::session_failed);
  ASSERT_TRUE(report.session_error.has_value());
  EXPECT_EQ(report.session_error->kind(), foldaway::SessionError::Kind::lock_held);
  EXPECT_TRUE(fs::exists(world.home.root() / "Sorted" / "report.pdf"));
}

TEST(TidyingUndo, UndoingAFixKeepsTheLearnedRuleItAdded) {
  World world;
  idle_file(world.home.downloads() / "report.pdf");
  sort_pdfs(world);
  const fs::path moved = world.home.root() / "Sorted" / "report.pdf";
  std::int64_t fix_run = 0;
  {
    auto opened = foldaway::LockedSession::open(world.home.root(), foldaway::LockedSession::IfNoRecord::create,
                                                foldaway::LockedSession::WhenHeld::refuse, world.filesystem,
                                                world.clock);
    foldaway::LockedSession& session = std::get<foldaway::LockedSession>(opened);
    const foldaway::FixOutcome fixed = session.mover().fix(foldaway::FixRequest{
        .source = moved, .identity = world.filesystem.file_state(moved).value(), .folder = world.home.root() / "Docs"});
    fix_run = fixed.run_id.value();
    session.record().add_learned_rule("pdf", world.home.root() / "Docs", fix_run, std::chrono::system_clock::now());
  }

  const UndoReport report = undo(world, fix_run);

  EXPECT_EQ(report.ended, UndoReport::Ended::tried);
  ASSERT_EQ(report.learned_rules_kept.size(), 1u);
  EXPECT_EQ(report.learned_rules_kept[0].extension, "pdf");
  EXPECT_FALSE(report.learned_rules_unreadable);
}

}  // namespace
