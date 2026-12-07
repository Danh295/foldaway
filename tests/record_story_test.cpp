// A file's story and "a file foldaway moved", read from the Record in-process over a real SQLite Record in a temp home
// folder written as the Mover writes it: fix chains are joined into one story, an undone Move says which Run put it
// back, a bare name finds every story, and a hard link elsewhere is not taken for the file foldaway moved.
#include <gtest/gtest.h>

#include <unistd.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include "database.hpp"
#include "journal.hpp"
#include "record.hpp"
#include "session_fixture.hpp"

namespace {
namespace fs = std::filesystem;
using foldaway::Database;
using foldaway::FileLookup;
using foldaway::FileStory;
using foldaway::MoveState;
using foldaway::Record;
using foldaway::RunKind;
using session_fixture::World;

// A Record being written as the Mover writes it.
struct Writer {
  explicit Writer(World& world) : world(world) {
    fs::create_directories(world.home.data_folder());
    database.emplace(world.home.database_path());
  }

  // Starts a Run of kind with one Move from original to destination and returns the Move's id.
  std::int64_t start(RunKind kind, const fs::path& original, const fs::path& destination, std::int64_t* run = nullptr,
                     std::optional<std::int64_t> reverses = std::nullopt,
                     std::optional<std::int64_t> fixes = std::nullopt, foldaway::FileState identity = {}) {
    foldaway::PlannedMove m;
    m.original = original;
    m.destination = destination;
    m.rule_name = kind == RunKind::sort ? "Everything" : "";
    m.reverses = reverses;
    m.fixes = fixes;
    m.identity = identity;
    std::vector<std::int64_t> ids;
    const std::int64_t id = database->start_run(kind, now, {m}, ids);
    if (run) *run = id;
    return ids.front();
  }

  World& world;
  std::optional<Database> database;
  Database::Time now = std::chrono::system_clock::now();
};

fs::path downloads(World& w, const std::string& name) { return w.home.downloads() / name; }
fs::path documents(World& w, const std::string& name) { return w.home.root() / "Documents" / name; }
fs::path work(World& w, const std::string& name) { return w.home.root() / "Work" / name; }

// Each story as its Moves' Run kinds and destinations, for comparing.
std::vector<std::vector<fs::path>> destinations(const std::vector<FileStory>& stories) {
  std::vector<std::vector<fs::path>> out;
  for (const FileStory& story : stories) {
    out.emplace_back();
    for (const auto& step : story) out.back().push_back(step.move.destination);
  }
  return out;
}

TEST(RecordStory, AFixChainIsOneStoryFoundByAnyOfItsPaths) {
  World world;
  Writer w(world);
  std::int64_t sort_run = 0;
  std::int64_t fix_run = 0;
  const std::int64_t first = w.start(RunKind::sort, downloads(world, "a.pdf"), documents(world, "a.pdf"), &sort_run);
  w.database->mark_done(first, w.now);
  const std::int64_t fix =
      w.start(RunKind::fix, documents(world, "a.pdf"), work(world, "a.pdf"), &fix_run, std::nullopt, first);
  w.database->mark_done(fix, w.now);
  const Record record(*w.database);

  for (const fs::path& path : {downloads(world, "a.pdf"), documents(world, "a.pdf"), work(world, "a.pdf")}) {
    const std::vector<FileStory> stories = record.file_stories(FileLookup::by_path(path));
    ASSERT_EQ(stories.size(), 1u) << path;
    ASSERT_EQ(stories[0].size(), 2u);
    EXPECT_EQ(stories[0][0].run_id, sort_run);
    EXPECT_EQ(stories[0][0].run_kind, RunKind::sort);
    EXPECT_EQ(stories[0][0].move.destination, documents(world, "a.pdf"));
    EXPECT_EQ(stories[0][1].run_id, fix_run);
    EXPECT_EQ(stories[0][1].run_kind, RunKind::fix);
    EXPECT_EQ(stories[0][1].move.destination, work(world, "a.pdf"));
  }
  EXPECT_TRUE(record.file_stories(FileLookup::by_path(work(world, "b.pdf"))).empty());
}

TEST(RecordStory, AnUndoneMoveSaysWhichRunPutItBackAndTheUndoRunsOwnMoveIsNotAStory) {
  World world;
  Writer w(world);
  const std::int64_t move = w.start(RunKind::sort, downloads(world, "a.pdf"), documents(world, "a.pdf"));
  w.database->mark_done(move, w.now);
  std::int64_t undo_run = 0;
  const std::int64_t back =
      w.start(RunKind::undo, documents(world, "a.pdf"), downloads(world, "a.pdf"), &undo_run, move);
  w.database->mark_reversed(back, move, w.now);

  const std::vector<FileStory> stories = Record(*w.database).file_stories(FileLookup::by_name("a.pdf"));

  ASSERT_EQ(stories.size(), 1u);
  ASSERT_EQ(stories[0].size(), 1u);
  EXPECT_EQ(stories[0][0].move.id, move);
  EXPECT_EQ(stories[0][0].move.state, MoveState::undone);
  EXPECT_EQ(stories[0][0].move.put_back_by, undo_run);
}

TEST(RecordStory, ABareNameFindsEveryStoryNewestFirstComparingNamesAsAMacDiskDoes) {
  World world;
  Writer w(world);
  const std::int64_t older = w.start(RunKind::sort, downloads(world, "Report.pdf"), documents(world, "Report.pdf"));
  w.database->mark_done(older, w.now);
  const std::int64_t unknown = w.start(RunKind::sort, downloads(world, "report.PDF"), work(world, "report.PDF"));
  w.database->mark_needs_review(unknown, "the file is in neither place", w.now);
  const std::int64_t other = w.start(RunKind::sort, downloads(world, "other.pdf"), documents(world, "other.pdf"));
  w.database->mark_done(other, w.now);

  const std::vector<FileStory> stories = Record(*w.database).file_stories(FileLookup::by_name("REPORT.pdf"));

  EXPECT_EQ(destinations(stories), (std::vector<std::vector<fs::path>>{{work(world, "report.PDF")},
                                                                      {documents(world, "Report.pdf")}}));
  ASSERT_EQ(stories.size(), 2u);
  EXPECT_EQ(stories[0][0].move.state, MoveState::needs_review);
  EXPECT_EQ(stories[1][0].move.state, MoveState::done);
}

TEST(RecordStory, ALookupMatchesTheSamePathsTheStoriesAreFoundBy) {
  World world;
  const FileLookup by_path = FileLookup::by_path(documents(world, "a.pdf"));
  EXPECT_TRUE(by_path.matches(documents(world, "A.PDF")));
  EXPECT_FALSE(by_path.matches(work(world, "a.pdf")));
  const FileLookup by_name = FileLookup::by_name("a.pdf");
  EXPECT_TRUE(by_name.matches(work(world, "A.pdf")));
  EXPECT_FALSE(by_name.matches(work(world, "b.pdf")));
}

void write_file(const fs::path& path) {
  fs::create_directories(path.parent_path());
  std::ofstream(path) << "x";
}

TEST(RecordStory, TheFileFoldawayMovedIsFoundByItsDoneMoveAndAHardLinkElsewhereIsNot) {
  World world;
  Writer w(world);
  write_file(documents(world, "a.pdf"));
  const foldaway::FileState state = *world.filesystem.file_state(documents(world, "a.pdf"));
  std::int64_t run = 0;
  const std::int64_t move =
      w.start(RunKind::sort, downloads(world, "a.pdf"), documents(world, "a.pdf"), &run, std::nullopt, std::nullopt,
              state);
  w.database->mark_done(move, w.now);
  fs::create_directories(work(world, ""));
  ASSERT_EQ(::link(documents(world, "a.pdf").c_str(), work(world, "a.pdf").c_str()), 0);
  ASSERT_EQ(::link(documents(world, "a.pdf").c_str(), documents(world, "b.pdf").c_str()), 0);
  const Record record(*w.database);

  const std::optional<foldaway::MoveOfFile> found =
      record.move_that_left_it_here(world.filesystem, documents(world, "a.pdf"), state);
  ASSERT_TRUE(found);
  EXPECT_EQ(found->id, move);
  EXPECT_EQ(found->run_id, run);
  EXPECT_EQ(found->original, downloads(world, "a.pdf"));
  EXPECT_EQ(found->rule_name, "Everything");
  // Typed with other letter case it is still the same entry.
  EXPECT_TRUE(record.move_that_left_it_here(world.filesystem, documents(world, "A.PDF"), state));
  EXPECT_FALSE(record.move_that_left_it_here(world.filesystem, work(world, "a.pdf"), state));
  EXPECT_FALSE(record.move_that_left_it_here(world.filesystem, documents(world, "b.pdf"), state));
}

TEST(RecordStory, AFileWhoseMoveWasPutBackIsNotOneFoldawayLeftThere) {
  World world;
  Writer w(world);
  write_file(documents(world, "a.pdf"));
  const foldaway::FileState state = *world.filesystem.file_state(documents(world, "a.pdf"));
  const std::int64_t move = w.start(RunKind::sort, downloads(world, "a.pdf"), documents(world, "a.pdf"), nullptr,
                                    std::nullopt, std::nullopt, state);
  w.database->mark_done(move, w.now);
  const std::int64_t back = w.start(RunKind::undo, documents(world, "a.pdf"), downloads(world, "a.pdf"), nullptr,
                                    move, std::nullopt, state);
  w.database->mark_reversed(back, move, w.now);

  EXPECT_FALSE(Record(*w.database).move_that_left_it_here(world.filesystem, documents(world, "a.pdf"), state));
}

}  // namespace
