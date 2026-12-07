// The Mover as a locked Session makes it, in-process: undo chooses its own Run and says why it took none, and fix
// works out from the Record where the file goes back to and which Move it fixes.
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "filesystem.hpp"

#include "mover.hpp"
#include "planner.hpp"
#include "session.hpp"
#include "session_fixture.hpp"

namespace {
namespace fs = std::filesystem;
using foldaway::LockedSession;
using foldaway::UndoOutcome;

void touch(const fs::path& path) {
  fs::create_directories(path.parent_path());
  std::ofstream(path) << "x";
}

struct World : session_fixture::World {
  LockedSession open() {
    auto opened = LockedSession::open(home.root(), LockedSession::IfNoRecord::create, LockedSession::WhenHeld::refuse,
                                      filesystem, clock);
    return std::move(std::get<LockedSession>(opened));
  }
  fs::path sorted() const { return home.root() / "Sorted"; }
  // A sort Run through a locked Session that moves every PDF in Downloads to ~/Sorted. Returns its Run id.
  std::int64_t sort_pdfs() {
    foldaway::RulesFile rules;
    rules.sources = {home.downloads()};
    rules.idle_hours = 0;
    foldaway::Rule pdfs;
    pdfs.name = "PDFs";
    pdfs.destination = sorted();
    pdfs.extensions = {"pdf"};
    rules.rules = {pdfs};
    LockedSession session = open();
    const foldaway::Planner planner(filesystem, clock, std::chrono::seconds(0));
    const foldaway::RunPlan run_plan{planner, planner.plan(rules)};
    const foldaway::RunOutcome outcome = session.mover().carry_out(run_plan);
    return outcome.run_id.value();
  }
};

TEST(MoverUndo, WithNoRunToUndoItSaysThereIsNoSuchRun) {
  World world;
  LockedSession session = world.open();

  const UndoOutcome outcome = session.mover().undo(std::nullopt);

  EXPECT_EQ(outcome.kind, UndoOutcome::Kind::no_such_run);
}

TEST(MoverUndo, ARunThatDoesNotExistIsNoSuchRun) {
  World world;
  LockedSession session = world.open();

  EXPECT_EQ(session.mover().undo(99).kind, UndoOutcome::Kind::no_such_run);
}

TEST(MoverUndo, WithNoRunAskedItPutsBackTheLatestRun) {
  World world;
  touch(world.home.downloads() / "report.pdf");
  const std::int64_t sorted = world.sort_pdfs();
  LockedSession session = world.open();

  const UndoOutcome outcome = session.mover().undo(std::nullopt);

  EXPECT_EQ(outcome.kind, UndoOutcome::Kind::tried);
  EXPECT_EQ(outcome.undoing, sorted);
  EXPECT_EQ(outcome.moved_back(), 1u);
  EXPECT_TRUE(fs::exists(world.home.downloads() / "report.pdf"));
}

TEST(MoverUndo, AnUndoRunIsAnUndo) {
  World world;
  touch(world.home.downloads() / "report.pdf");
  world.sort_pdfs();
  const std::int64_t undo_run = world.open().mover().undo(std::nullopt).run_id.value();
  LockedSession session = world.open();

  EXPECT_EQ(session.mover().undo(undo_run).kind, UndoOutcome::Kind::is_an_undo);
}

TEST(MoverUndo, ARunWhoseFilesAreAllBackHasNothingLeft) {
  World world;
  touch(world.home.downloads() / "report.pdf");
  const std::int64_t sorted = world.sort_pdfs();
  world.open().mover().undo(sorted);
  LockedSession session = world.open();

  const UndoOutcome outcome = session.mover().undo(sorted);

  EXPECT_EQ(outcome.kind, UndoOutcome::Kind::nothing_left);
  EXPECT_EQ(outcome.undoing, sorted);
}

TEST(MoverUndo, OnceEveryRunIsBackThereIsNoRunLeftToUndo) {
  World world;
  touch(world.home.downloads() / "report.pdf");
  world.sort_pdfs();
  world.open().mover().undo(std::nullopt);
  LockedSession session = world.open();

  EXPECT_EQ(session.mover().undo(std::nullopt).kind, UndoOutcome::Kind::no_such_run);
}

TEST(MoverFix, UndoingAFixOfAMovedFilePutsItBackWhereFoldawayFirstFoundIt) {
  World world;
  touch(world.home.downloads() / "report.pdf");
  world.sort_pdfs();
  const fs::path moved = world.sorted() / "report.pdf";
  const fs::path folder = world.home.root() / "Taxes";

  std::optional<std::int64_t> fix_run;
  {
    LockedSession session = world.open();
    const auto identity = world.filesystem.file_state(moved);
    ASSERT_TRUE(identity);
    const foldaway::FixOutcome fixed =
        session.mover().fix(foldaway::FixRequest{.source = moved, .identity = *identity, .folder = folder});
    ASSERT_TRUE(fixed.done);
    fix_run = fixed.run_id;
  }
  ASSERT_TRUE(fs::exists(folder / "report.pdf"));

  LockedSession session = world.open();
  const UndoOutcome outcome = session.mover().undo(fix_run);

  EXPECT_EQ(outcome.moved_back(), 1u);
  EXPECT_TRUE(fs::exists(world.home.downloads() / "report.pdf"));
  EXPECT_FALSE(fs::exists(moved));
  // The Move the fix replaced is not done any more, so the sort Run has nothing left to put back.
  EXPECT_EQ(session.mover().undo(std::nullopt).kind, UndoOutcome::Kind::no_such_run);
}

TEST(MoverFix, UndoingAFixOfAFileInASourceFolderPutsItBackThere) {
  World world;
  const fs::path file = world.home.downloads() / "notes.txt";
  touch(file);
  const fs::path folder = world.home.root() / "Notes";
  LockedSession first = world.open();
  const auto identity = world.filesystem.file_state(file);
  ASSERT_TRUE(identity);
  const std::int64_t fix_run =
      first.mover().fix(foldaway::FixRequest{.source = file, .identity = *identity, .folder = folder}).run_id.value();

  const UndoOutcome outcome = first.mover().undo(fix_run);

  EXPECT_EQ(outcome.moved_back(), 1u);
  EXPECT_TRUE(fs::exists(file));
}

}  // namespace
