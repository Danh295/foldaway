// The Record's typed reads, in-process, over a real SQLite Record in a temp home folder written as the Mover writes
// it: Move states, Run kinds and Run states come back as enumerations, and the stored Skip-reason text is matched only
// inside the Record ("move failed", alone or with the system's words in brackets).
#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "database.hpp"
#include "journal.hpp"
#include "record.hpp"
#include "session.hpp"
#include "session_fixture.hpp"

namespace {
namespace fs = std::filesystem;
using foldaway::Database;
using foldaway::MoveState;
using foldaway::Record;
using foldaway::RunKind;
using foldaway::RunState;
using session_fixture::World;

// A Record being written as the Mover writes it.
struct Writer {
  explicit Writer(World& world) : world(world) {
    fs::create_directories(world.home.data_folder());
    database.emplace(world.home.database_path());
  }

  // Starts a Run of kind with one Move per name (from ~/Downloads to ~/Documents) and returns their ids.
  std::vector<std::int64_t> start(RunKind kind, const std::vector<std::string>& names, std::int64_t* run = nullptr,
                                  std::optional<std::int64_t> reverses = std::nullopt) {
    std::vector<foldaway::PlannedMove> moves;
    for (const std::string& name : names) {
      foldaway::PlannedMove m;
      m.original = world.home.downloads() / name;
      m.destination = world.home.root() / "Documents" / name;
      m.rule_name = "Everything";
      m.reverses = reverses;
      moves.push_back(m);
    }
    std::vector<std::int64_t> ids;
    const std::int64_t id = database->start_run(kind, now, moves, ids);
    if (run) *run = id;
    return ids;
  }

  World& world;
  std::optional<Database> database;
  Database::Time now = std::chrono::system_clock::now();
};

std::vector<std::string> names(const std::vector<foldaway::MoveRecord>& moves) {
  std::vector<std::string> out;
  for (const auto& m : moves) out.push_back(m.original.filename().string());
  return out;
}

TEST(Record, OnlyMoveFailedCountsAsAFailureWorthShowingWithOrWithoutItsWordsInBrackets) {
  EXPECT_TRUE(foldaway::is_move_failure("move failed"));
  EXPECT_TRUE(foldaway::is_move_failure("move failed (Operation not permitted)"));
  EXPECT_TRUE(foldaway::is_move_failure("move failed (a detail (with brackets))"));
  EXPECT_FALSE(foldaway::is_move_failure("move failed:x"));
  EXPECT_FALSE(foldaway::is_move_failure("move failedX"));
  EXPECT_FALSE(foldaway::is_move_failure("folder changed since planning"));
  EXPECT_FALSE(foldaway::is_move_failure("interrupted"));
  EXPECT_FALSE(foldaway::is_move_failure(""));
}

TEST(Record, DoneAndUndoneCountAsMovedAndNothingElseDoes) {
  EXPECT_TRUE(foldaway::counts_as_moved(MoveState::done));
  EXPECT_TRUE(foldaway::counts_as_moved(MoveState::undone));
  EXPECT_FALSE(foldaway::counts_as_moved(MoveState::planned));
  EXPECT_FALSE(foldaway::counts_as_moved(MoveState::failed));
  EXPECT_FALSE(foldaway::counts_as_moved(MoveState::needs_review));
}

TEST(Record, StatusGivesTheLastRunTypedWithOnlyTheMovesTheSystemRefused) {
  World world;
  Writer w(world);
  std::int64_t run = 0;
  const auto ids = w.start(RunKind::sort, {"a.pdf", "b.pdf", "c.pdf", "d.pdf", "e.pdf"}, &run);
  w.database->mark_done(ids[0], w.now);
  w.database->mark_failed(ids[1], "move failed (Operation not permitted)", w.now);
  w.database->mark_failed(ids[2], "folder changed since planning", w.now);
  w.database->mark_failed(ids[3], "move failed", w.now);
  w.database->mark_failed(ids[4], "move failedX", w.now);
  w.database->finish_run(run, w.now, {});

  const foldaway::StatusFacts status = Record(*w.database).status();

  ASSERT_TRUE(status.last_run);
  EXPECT_EQ(status.last_run->id, run);
  EXPECT_EQ(status.last_run->kind, RunKind::sort);
  EXPECT_EQ(status.last_run->state, RunState::finished);
  EXPECT_EQ(status.last_run->moved, 1);
  EXPECT_EQ(status.last_run->undone, 0);
  EXPECT_EQ(names(status.last_run->failed_moves), (std::vector<std::string>{"b.pdf", "d.pdf"}));
  EXPECT_EQ(status.last_run->failed_moves[0].state, MoveState::failed);
  EXPECT_EQ(status.last_run->failed_moves[0].reason, "move failed (Operation not permitted)");
  EXPECT_FALSE(status.last_error);
  EXPECT_TRUE(status.needs_review.empty());
  EXPECT_FALSE(status.backlog_cutoff);
}

TEST(Record, ARunWhoseOnlyFailuresWereNotRefusedByTheSystemIsNotTheLastRun) {
  World world;
  Writer w(world);
  std::int64_t moved_run = 0;
  const auto first = w.start(RunKind::sort, {"a.pdf"}, &moved_run);
  w.database->mark_done(first[0], w.now);
  w.database->finish_run(moved_run, w.now, {});
  std::int64_t later = 0;
  const auto second = w.start(RunKind::sort, {"b.pdf"}, &later);
  w.database->mark_failed(second[0], "folder changed since planning", w.now);
  w.database->finish_run(later, w.now, {});

  const foldaway::StatusFacts status = Record(*w.database).status();

  ASSERT_TRUE(status.last_run);
  EXPECT_EQ(status.last_run->id, moved_run);
  EXPECT_TRUE(status.last_run->failed_moves.empty());
}

TEST(Record, StatusGivesAnInterruptedRunTheNeedsReviewMovesAndTheBacklogCutoff) {
  World world;
  Writer w(world);
  std::int64_t run = 0;
  const auto ids = w.start(RunKind::fix, {"a.pdf", "b.pdf"}, &run);
  w.database->mark_done(ids[0], w.now);
  w.database->mark_needs_review(ids[1], "the rename gave an unexpected error", w.now);
  w.database->interrupt_settled_runs(w.now);
  w.database->keep_backlog_cutoff(w.now);

  const foldaway::StatusFacts status = Record(*w.database).status();

  ASSERT_TRUE(status.last_run);
  EXPECT_EQ(status.last_run->kind, RunKind::fix);
  EXPECT_EQ(status.last_run->state, RunState::interrupted);
  EXPECT_EQ(names(status.needs_review), std::vector<std::string>{"b.pdf"});
  EXPECT_EQ(status.needs_review[0].state, MoveState::needs_review);
  ASSERT_TRUE(status.backlog_cutoff);
  EXPECT_EQ(std::chrono::duration_cast<std::chrono::microseconds>(*status.backlog_cutoff - w.now).count(), 0);
}

TEST(Record, ReviewLookupGivesTypedStatesForAMoveAndTheMoveItPutsBack) {
  World world;
  Writer w(world);
  std::int64_t sort_run = 0;
  const auto sorted = w.start(RunKind::sort, {"a.pdf", "b.pdf"}, &sort_run);
  w.database->mark_done(sorted[0], w.now);
  w.database->finish_run(sort_run, w.now, {});
  std::int64_t undo_run = 0;
  const auto undo = w.start(RunKind::undo, {"a.pdf"}, &undo_run, sorted[0]);
  w.database->mark_needs_review(undo[0], "the rename gave an unexpected error", w.now);
  const Record record(*w.database);

  const std::optional<foldaway::ReviewMove> reverse = record.move_for_review(undo[0]);
  const std::optional<foldaway::ReviewMove> planned = record.move_for_review(sorted[1]);

  ASSERT_TRUE(reverse);
  EXPECT_EQ(reverse->state, MoveState::needs_review);
  EXPECT_FALSE(reverse->resolved);
  EXPECT_EQ(reverse->reversed_run, sort_run);
  EXPECT_EQ(reverse->reversed_state, MoveState::done);
  ASSERT_TRUE(planned);
  EXPECT_EQ(planned->state, MoveState::planned);
  EXPECT_FALSE(planned->reversed_run);
  EXPECT_FALSE(planned->reversed_state);
  EXPECT_FALSE(record.move_for_review(999));
}

TEST(Record, HoldsAreBothPathsOfEachNeedsReviewMoveNotYetResolved) {
  World world;
  Writer w(world);
  const auto ids = w.start(RunKind::sort, {"a.pdf", "b.pdf"});
  w.database->mark_needs_review(ids[0], "the rename gave an unexpected error", w.now);
  w.database->mark_needs_review(ids[1], "the rename gave an unexpected error", w.now);
  w.database->resolve_review(ids[1], w.now);

  const std::vector<foldaway::ReviewHold> holds = Record(*w.database).holds();

  ASSERT_EQ(holds.size(), 2u);
  for (const auto& hold : holds) EXPECT_EQ(hold.move_id, ids[0]);
  EXPECT_EQ(holds[0].path.filename(), "a.pdf");
  EXPECT_EQ(holds[1].path.filename(), "a.pdf");
  EXPECT_NE(holds[0].path, holds[1].path);
}

TEST(Record, LearnedRulesAllEnabledAndAddedByARun) {
  World world;
  Writer w(world);
  std::int64_t first = 0;
  std::int64_t second = 0;
  w.start(RunKind::fix, {}, &first);
  w.start(RunKind::fix, {}, &second);
  std::vector<foldaway::LearnedRule> off;
  const std::int64_t xyz = w.database->add_learned_rule("xyz", world.home.root() / "Docs", first, w.now, off);
  const std::int64_t abc = w.database->add_learned_rule("abc", world.home.root() / "Docs", second, w.now, off);
  w.database->switch_learned_rule(xyz, false, off);
  const Record record(*w.database);

  const auto ids = [](const std::vector<foldaway::LearnedRule>& rules) {
    std::vector<std::int64_t> out;
    for (const auto& r : rules) out.push_back(r.id);
    return out;
  };
  EXPECT_EQ(ids(record.learned_rules()), (std::vector<std::int64_t>{xyz, abc}));
  EXPECT_EQ(ids(record.enabled_learned_rules()), std::vector<std::int64_t>{abc});
  EXPECT_EQ(ids(record.learned_rules_added_by(first)), std::vector<std::int64_t>{xyz});
}

TEST(Record, RunKindIsTypedAndUndoTakesTheLatestUndoableRun) {
  World world;
  Writer w(world);
  std::int64_t sort_run = 0;
  const auto ids = w.start(RunKind::sort, {"a.pdf"}, &sort_run);
  w.database->mark_done(ids[0], w.now);
  w.database->finish_run(sort_run, w.now, {});
  std::int64_t undo_run = 0;
  w.start(RunKind::undo, {}, &undo_run);
  const Record record(*w.database);

  EXPECT_EQ(record.run_kind(sort_run), RunKind::sort);
  EXPECT_EQ(record.run_kind(undo_run), RunKind::undo);
  EXPECT_FALSE(record.run_kind(999));
  EXPECT_EQ(record.latest_undoable_run(), sort_run);
}

TEST(Record, AnUnlockedSessionReadsThroughTheRecord) {
  World world;
  {
    Writer w(world);
    w.database->keep_backlog_cutoff(w.now);
  }

  const std::optional<foldaway::UnlockedSession> session = foldaway::UnlockedSession::open(world.home.root());

  ASSERT_TRUE(session);
  EXPECT_TRUE(session->record().backlog_cutoff());
}

}  // namespace
