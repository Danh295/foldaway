// The Record's Receipt facts, in-process, over a real SQLite Record in a temp home folder written as the Mover writes
// it: what each Run moved (grouped by Rule and folder), put back, left alone, needs review, resolved and left
// unfinished, and whether it can be undone. The "words (detail)" split of a stored reason happens only in the Record.
#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "database.hpp"
#include "journal.hpp"
#include "record.hpp"
#include "session_fixture.hpp"

namespace {
namespace fs = std::filesystem;
using foldaway::Database;
using foldaway::MoveState;
using foldaway::ReceiptFacts;
using foldaway::Record;
using foldaway::RunKind;
using foldaway::RunState;
using foldaway::SkipCount;
using session_fixture::World;

// A Record being written as the Mover writes it.
struct Writer {
  explicit Writer(World& world) : world(world) {
    fs::create_directories(world.home.data_folder());
    database.emplace(world.home.database_path());
  }

  // Starts a Run of kind with one Move per (name, rule, folder under home) and returns their ids.
  struct Planned {
    std::string name;
    std::string rule = "Everything";
    std::string folder = "Documents";
    std::optional<std::int64_t> reverses;
  };
  std::vector<std::int64_t> start(RunKind kind, const std::vector<Planned>& planned, std::int64_t& run) {
    std::vector<foldaway::PlannedMove> moves;
    for (const Planned& p : planned) {
      foldaway::PlannedMove m;
      m.original = world.home.downloads() / p.name;
      m.destination = world.home.root() / p.folder / p.name;
      m.rule_name = p.rule;
      m.reverses = p.reverses;
      moves.push_back(m);
    }
    std::vector<std::int64_t> ids;
    run = database->start_run(kind, now, moves, ids);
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

const ReceiptFacts& receipt_of(const std::vector<ReceiptFacts>& receipts, std::int64_t run) {
  for (const ReceiptFacts& r : receipts) {
    if (r.id == run) return r;
  }
  throw std::runtime_error("no Receipt for Run " + std::to_string(run));
}

TEST(RecordReceipts, AFinishedRunGroupsWhatItMovedAndKeepsWhatItSavedAsLeftAlone) {
  World world;
  Writer w(world);
  std::int64_t run = 0;
  const auto ids = w.start(RunKind::sort,
                           {{.name = "a.pdf", .rule = "PDFs", .folder = "Docs"},
                            {.name = "b.jpg", .rule = "Images", .folder = "Pictures"},
                            {.name = "c.pdf", .rule = "PDFs", .folder = "Docs"},
                            {.name = "d.pdf", .rule = "PDFs", .folder = "Docs"},
                            {.name = "e.pdf", .rule = "PDFs", .folder = "Docs"},
                            {.name = "f.pdf", .rule = "PDFs", .folder = "Docs"}},
                           run);
  w.database->mark_done(ids[0], w.now);
  w.database->mark_done(ids[1], w.now);
  w.database->mark_done(ids[2], w.now);
  w.database->mark_needs_review(ids[3], "the rename gave an unexpected error", w.now);
  w.database->mark_needs_review(ids[4], "the rename gave an unexpected error", w.now);
  w.database->resolve_review(ids[4], w.now);
  w.database->mark_failed(ids[5], "folder changed since planning (it was renamed)", w.now);
  const SkipCount saved{.reason = "not idle yet", .count = 4, .examples = {"x.zip", "y.zip", "z.zip"}};
  w.database->finish_run(run, w.now, {saved});

  const std::vector<ReceiptFacts> receipts = Record(*w.database).receipts();

  ASSERT_EQ(receipts.size(), 1u);
  const ReceiptFacts& r = receipts[0];
  EXPECT_EQ(r.id, run);
  EXPECT_EQ(r.kind, RunKind::sort);
  EXPECT_EQ(r.state, RunState::finished);
  EXPECT_FALSE(r.undid);
  ASSERT_EQ(r.groups.size(), 2u);
  EXPECT_EQ(r.groups[0].rule_name, "PDFs");
  EXPECT_EQ(r.groups[0].folder, world.home.root() / "Docs");
  EXPECT_EQ(names(r.groups[0].moves), (std::vector<std::string>{"a.pdf", "c.pdf"}));
  EXPECT_EQ(r.groups[1].rule_name, "Images");
  EXPECT_EQ(names(r.groups[1].moves), std::vector<std::string>{"b.jpg"});
  EXPECT_EQ(r.moved, 3);
  EXPECT_EQ(r.put_back, 0);
  EXPECT_EQ(r.unfinished, 0);
  // A finished Run's left-alone facts are what it saved, not its failed Moves.
  ASSERT_EQ(r.left_alone.size(), 1u);
  EXPECT_EQ(r.left_alone[0].reason, "not idle yet");
  EXPECT_EQ(r.left_alone[0].count, 4);
  EXPECT_EQ(r.left_alone[0].examples, (std::vector<std::string>{"x.zip", "y.zip", "z.zip"}));
  EXPECT_EQ(names(r.needs_review), std::vector<std::string>{"d.pdf"});
  EXPECT_EQ(r.resolved, 1);
  EXPECT_TRUE(r.undoable);
}

TEST(RecordReceipts, AnInterruptedRunShowsItsRefusedMovesSplitIntoWordsAndDetail) {
  World world;
  Writer w(world);
  std::int64_t run = 0;
  const auto ids = w.start(RunKind::sort,
                           {{.name = "a.pdf"}, {.name = "b.pdf"}, {.name = "c.pdf"}, {.name = "d.pdf"},
                            {.name = "e.pdf"}, {.name = "f.pdf"}},
                           run);
  w.database->mark_done(ids[0], w.now);
  w.database->mark_failed(ids[1], "move failed (Operation not permitted)", w.now);
  w.database->mark_failed(ids[2], "folder changed since planning", w.now);
  w.database->mark_failed(ids[3], "move failed (Permission denied)", w.now);
  w.database->mark_failed(ids[4], "move failed (no closing bracket", w.now);
  w.database->mark_failed(ids[5], "move failed (a (nested) detail)", w.now);
  // Recovery found it stopped part way, with every Move settled.
  w.database->interrupt_settled_runs(w.now);

  const ReceiptFacts r = receipt_of(Record(*w.database).receipts(), run);

  EXPECT_EQ(r.state, RunState::interrupted);
  EXPECT_EQ(r.moved, 1);
  EXPECT_EQ(r.unfinished, 0);
  ASSERT_EQ(r.left_alone.size(), 2u);
  EXPECT_EQ(r.left_alone[0].reason, "move failed");
  EXPECT_EQ(r.left_alone[0].count, 4);
  // At most three examples, each the file's name and the detail in brackets; a reason with no closing bracket keeps
  // its words but shows no detail.
  EXPECT_EQ(r.left_alone[0].examples,
            (std::vector<std::string>{"b.pdf (Operation not permitted)", "d.pdf (Permission denied)", "e.pdf"}));
  EXPECT_EQ(r.left_alone[1].reason, "folder changed since planning");
  EXPECT_EQ(r.left_alone[1].count, 1);
  EXPECT_EQ(r.left_alone[1].examples, std::vector<std::string>{"c.pdf"});
  EXPECT_TRUE(r.undoable);
}

TEST(RecordReceipts, AStillRunningRunsFailedMovesAreItsLeftAloneSoFar) {
  World world;
  Writer w(world);
  std::int64_t run = 0;
  const auto ids = w.start(RunKind::sort, {{.name = "a.pdf"}, {.name = "b.pdf"}}, run);
  w.database->mark_failed(ids[0], "move failed (a (nested) detail)", w.now);

  const ReceiptFacts r = receipt_of(Record(*w.database).receipts(), run);

  EXPECT_EQ(r.state, RunState::running);
  EXPECT_EQ(r.moved, 0);
  EXPECT_EQ(r.unfinished, 1);
  ASSERT_EQ(r.left_alone.size(), 1u);
  EXPECT_EQ(r.left_alone[0].examples, std::vector<std::string>{"a.pdf (a (nested) detail)"});
  // Nothing moved yet, so nothing to undo.
  EXPECT_FALSE(r.undoable);
}

TEST(RecordReceipts, AnUndoneRunCountsWhatWasPutBackAndIsUndoableOnlyWhileSomethingIsStillMoved) {
  World world;
  Writer w(world);
  std::int64_t partly = 0;
  const auto p = w.start(RunKind::sort, {{.name = "a.pdf"}, {.name = "b.pdf"}}, partly);
  w.database->mark_done(p[0], w.now);
  w.database->mark_done(p[1], w.now);
  w.database->finish_run(partly, w.now, {});
  std::int64_t wholly = 0;
  const auto q = w.start(RunKind::fix, {{.name = "c.pdf"}}, wholly);
  w.database->mark_done(q[0], w.now);
  w.database->finish_run(wholly, w.now, {});
  std::int64_t undo_partly = 0;
  const auto u1 = w.start(RunKind::undo, {{.name = "a.pdf", .reverses = p[0]}}, undo_partly);
  w.database->mark_reversed(u1[0], p[0], w.now);
  w.database->finish_run(undo_partly, w.now, {});
  std::int64_t undo_wholly = 0;
  const auto u2 = w.start(RunKind::undo, {{.name = "c.pdf", .reverses = q[0]}}, undo_wholly);
  w.database->mark_reversed(u2[0], q[0], w.now);
  w.database->finish_run(undo_wholly, w.now, {});

  const std::vector<ReceiptFacts> receipts = Record(*w.database).receipts();

  // Newest first.
  ASSERT_EQ(receipts.size(), 4u);
  EXPECT_EQ(receipts[0].id, undo_wholly);
  EXPECT_EQ(receipts[3].id, partly);
  const ReceiptFacts& a = receipt_of(receipts, partly);
  EXPECT_EQ(a.moved, 2);
  EXPECT_EQ(a.put_back, 1);
  ASSERT_EQ(a.groups.size(), 1u);
  EXPECT_EQ(a.groups[0].moves[0].state, MoveState::undone);
  EXPECT_EQ(a.groups[0].moves[0].put_back_by, undo_partly);
  EXPECT_EQ(a.groups[0].moves[1].state, MoveState::done);
  EXPECT_TRUE(a.undoable);
  const ReceiptFacts& c = receipt_of(receipts, wholly);
  EXPECT_EQ(c.kind, RunKind::fix);
  EXPECT_EQ(c.moved, 1);
  EXPECT_EQ(c.put_back, 1);
  EXPECT_FALSE(c.undoable);
}

TEST(RecordReceipts, AnUndoRunNamesTheRunItUndidAndIsNeverUndoable) {
  World world;
  Writer w(world);
  std::int64_t sort_run = 0;
  const auto s = w.start(RunKind::sort, {{.name = "a.pdf"}}, sort_run);
  w.database->mark_done(s[0], w.now);
  w.database->finish_run(sort_run, w.now, {});
  std::int64_t undo_run = 0;
  const auto u = w.start(RunKind::undo, {{.name = "a.pdf", .reverses = s[0]}}, undo_run);
  w.database->mark_reversed(u[0], s[0], w.now);
  w.database->finish_run(undo_run, w.now, {});

  const ReceiptFacts r = receipt_of(Record(*w.database).receipts(), undo_run);

  EXPECT_EQ(r.kind, RunKind::undo);
  EXPECT_EQ(r.undid, sort_run);
  EXPECT_EQ(r.moved, 1);
  EXPECT_EQ(r.put_back, 0);
  EXPECT_FALSE(r.undoable);
}

TEST(RecordReceipts, ARecordWithNoRunThatMovedAFileHasNoReceipts) {
  World world;
  Writer w(world);
  std::int64_t run = 0;
  const auto ids = w.start(RunKind::sort, {{.name = "a.pdf"}}, run);
  w.database->mark_failed(ids[0], "folder changed since planning", w.now);
  w.database->finish_run(run, w.now, {});

  EXPECT_TRUE(Record(*w.database).receipts().empty());
}

}  // namespace
