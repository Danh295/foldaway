// Record edits (review resolve, rules learned on/off), in-process: each command opens an unlocked Session in a temp
// home folder, changes the Record and returns a report; these tests check the report's values and what the Record
// holds afterwards. The exact text the CLI renders is proven by the binary tests (review_test, fix_test).
#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include "database.hpp"
#include "journal.hpp"
#include "lock.hpp"
#include "record_edits.hpp"
#include "session_fixture.hpp"

namespace {
namespace fs = std::filesystem;
using foldaway::Database;
using foldaway::LearnedSwitchReport;
using foldaway::MoveState;
using foldaway::RecordUnreadable;
using foldaway::ReviewResolveReport;
using session_fixture::World;
using Outcome = ReviewResolveReport::Outcome;
using Undo = ReviewResolveReport::Undo;

// Writes a Record in the home folder as the commands that change files would have left it.
struct Writer {
  explicit Writer(World& world) : world(world) {
    fs::create_directories(world.home.data_folder());
    database.emplace(world.home.database_path());
  }

  foldaway::PlannedMove move(const std::string& name) {
    foldaway::PlannedMove m;
    m.original = world.home.downloads() / name;
    m.destination = world.home.root() / "Documents" / name;
    m.rule_name = "Everything";
    return m;
  }

  // A sort Run with one Move; returns the Move's id. The Move is left as planned.
  std::int64_t sort_move(const std::string& name) {
    std::vector<std::int64_t> ids;
    database->start_run(foldaway::RunKind::sort, now, {move(name)}, ids);
    return ids[0];
  }

  // A sort Run with one Move whose outcome cannot be told; returns the Move's id.
  std::int64_t needs_review_sort_move(const std::string& name) {
    const std::int64_t id = sort_move(name);
    database->mark_needs_review(id, "move failed (odd)", now);
    return id;
  }

  // A done sort Move and an undo Run's Move putting it back, which needs review.
  struct UndoMoves {
    std::int64_t sort_run = 0;
    std::int64_t done_move = 0;  // the sort Run's Move
    std::int64_t undo_move = 0;  // the undo Run's Move, needing review
  };
  UndoMoves needs_review_undo_move(const std::string& name) {
    UndoMoves made;
    std::vector<std::int64_t> ids;
    made.sort_run = database->start_run(foldaway::RunKind::sort, now, {move(name)}, ids);
    made.done_move = ids[0];
    database->mark_done(made.done_move, now);
    database->finish_run(made.sort_run, now, {});
    made.undo_move = undo_move(name, made.done_move);
    database->mark_needs_review(made.undo_move, "move failed (odd)", now);
    return made;
  }

  // An undo Run with one planned Move putting back the done Move reverses; returns the undo's Move.
  std::int64_t undo_move(const std::string& name, std::int64_t reverses) {
    foldaway::PlannedMove back;
    back.original = world.home.root() / "Documents" / name;
    back.destination = world.home.downloads() / name;
    back.rule_name = "Undo";
    back.reverses = reverses;
    std::vector<std::int64_t> ids;
    database->start_run(foldaway::RunKind::undo, now, {back}, ids);
    return ids[0];
  }

  // A Learned rule added by a fix Run of its own. Returns the rule's id.
  std::int64_t learned_rule(const std::string& extension, const fs::path& destination) {
    std::vector<std::int64_t> ids;
    const std::int64_t run = database->start_run(foldaway::RunKind::fix, now, {}, ids);
    std::vector<foldaway::LearnedRule> switched_off;
    return database->add_learned_rule(extension, destination, run, now, switched_off);
  }

  World& world;
  std::optional<Database> database;
  Database::Time now = std::chrono::system_clock::now();
};

void make_unreadable(World& world) {
  fs::create_directories(world.home.data_folder());
  std::ofstream(world.home.database_path()) << "this is not a database, but it is long enough to look like one....";
}

ReviewResolveReport resolve(World& world, std::int64_t move_id) {
  return foldaway::record_edits::review_resolve(world.home.root(), move_id, world.clock);
}

// An unlocked Session's Record makes the Record edits but none of the saves made under the Lock (a plain Record
// makes them all, so these checks can fail).
template <typename R>
concept MakesRecordEdits = requires(R record) {
  record.resolve_review(1, Database::Time{});
  record.switch_learned_rule(1, true);
};
template <typename R>
concept MakesLockedSaves = requires(R record) {
  record.keep_backlog_cutoff(Database::Time{});
} || requires(R record) {
  record.clear_backlog_cutoff();
} || requires(R record) {
  record.add_learned_rule("xyz", "/", 1, Database::Time{});
} || requires(R record) {
  record.save_last_error({}, Database::Time{});
};
static_assert(MakesRecordEdits<foldaway::UnlockedRecord>);
static_assert(!MakesLockedSaves<foldaway::UnlockedRecord>);
static_assert(MakesLockedSaves<foldaway::Record>);

// --- review resolve

TEST(RecordEditsReviewResolve, ResolvingASortMoveSaysItIsNotUndoable) {
  World world;
  Writer w(world);
  const std::int64_t id = w.needs_review_sort_move("a.pdf");

  const ReviewResolveReport report = resolve(world, id);

  EXPECT_EQ(report.outcome, Outcome::resolved);
  EXPECT_EQ(report.move.id, id);
  EXPECT_EQ(report.move.original, world.home.downloads() / "a.pdf");
  EXPECT_EQ(report.move.destination, world.home.root() / "Documents" / "a.pdf");
  EXPECT_EQ(report.undo, Undo::never_recorded_as_done);
  EXPECT_TRUE(w.database->move_for_review(id)->resolved);
}

TEST(RecordEditsReviewResolve, ResolvingAnUndoMoveWhoseMoveIsDoneSaysThatMoveIsUndoableAgain) {
  World world;
  Writer w(world);
  const Writer::UndoMoves made = w.needs_review_undo_move("a.pdf");

  const ReviewResolveReport report = resolve(world, made.undo_move);

  EXPECT_EQ(report.outcome, Outcome::resolved);
  EXPECT_EQ(report.undo, Undo::putting_back_undoable_again);
  EXPECT_EQ(report.move.reversed_run, made.sort_run);
}

TEST(RecordEditsReviewResolve, ResolvingAnUndoMoveWhoseMoveIsNoLongerDoneSaysUndoIsUnchanged) {
  World world;
  Writer w(world);
  const Writer::UndoMoves made = w.needs_review_undo_move("a.pdf");
  // A later undo put the file back, so the sort Run's Move is undone.
  w.database->mark_reversed(w.undo_move("a.pdf", made.done_move), made.done_move, w.now);

  const ReviewResolveReport report = resolve(world, made.undo_move);

  EXPECT_EQ(report.outcome, Outcome::resolved);
  EXPECT_EQ(report.undo, Undo::putting_back_unchanged);
  EXPECT_EQ(report.move.reversed_state, MoveState::undone);
}

TEST(RecordEditsReviewResolve, ResolvingTwiceSaysItIsAlreadyResolved) {
  World world;
  Writer w(world);
  const std::int64_t id = w.needs_review_sort_move("a.pdf");
  resolve(world, id);

  EXPECT_EQ(resolve(world, id).outcome, Outcome::already_resolved);
}

TEST(RecordEditsReviewResolve, AMoveThatDoesNotNeedReviewIsSaidWithItsStateAndLeftAsItIs) {
  World world;
  Writer w(world);
  const std::int64_t id = w.sort_move("a.pdf");

  const ReviewResolveReport report = resolve(world, id);

  EXPECT_EQ(report.outcome, Outcome::does_not_need_review);
  EXPECT_EQ(report.move.state, MoveState::planned);
  EXPECT_EQ(w.database->move_for_review(id)->state, MoveState::planned);
}

TEST(RecordEditsReviewResolve, AMoveThatDoesNotExistIsNoSuchMove) {
  World world;
  Writer w(world);
  w.needs_review_sort_move("a.pdf");

  const ReviewResolveReport report = resolve(world, 999);

  EXPECT_EQ(report.outcome, Outcome::no_such_move);
  EXPECT_EQ(report.move_id, 999);
}

TEST(RecordEditsReviewResolve, WithNoRecordThereIsNoSuchMoveAndNothingIsMade) {
  World world;

  EXPECT_EQ(resolve(world, 1).outcome, Outcome::no_such_move);
  EXPECT_FALSE(fs::exists(world.home.data_folder()));
}

TEST(RecordEditsReviewResolve, ItDoesNotWaitForTheLock) {
  World world;
  Writer w(world);
  const std::int64_t id = w.needs_review_sort_move("a.pdf");
  const std::optional<foldaway::Lock> held = foldaway::Lock::try_take(world.home.lock_path());
  ASSERT_TRUE(held);

  EXPECT_EQ(resolve(world, id).outcome, Outcome::resolved);
}

TEST(RecordEditsReviewResolve, ARecordThatCannotBeReadIsAnError) {
  World world;
  make_unreadable(world);

  EXPECT_THROW(resolve(world, 1), RecordUnreadable);
}

// --- rules learned on/off

LearnedSwitchReport switch_rule(World& world, std::int64_t id, bool on) {
  return foldaway::record_edits::switch_learned_rule(world.home.root(), foldaway::LearnedSwitch{id, on});
}

TEST(RecordEditsSwitchLearnedRule, SwitchingOffSaysTheRuleIsNowOff) {
  World world;
  Writer w(world);
  const std::int64_t id = w.learned_rule("xyz", world.home.root() / "Docs");

  const LearnedSwitchReport report = switch_rule(world, id, false);

  ASSERT_TRUE(report.switched);
  EXPECT_EQ(report.switched->rule.id, id);
  EXPECT_FALSE(report.switched->rule.enabled);
  EXPECT_EQ(report.switched->rule.destination, world.home.root() / "Docs");
  EXPECT_TRUE(report.switched->switched_off.empty());
  EXPECT_FALSE(w.database->learned_rules()[0].enabled);
}

TEST(RecordEditsSwitchLearnedRule, SwitchingOnTurnsOffTheOtherForItsExtension) {
  World world;
  Writer w(world);
  const std::int64_t first = w.learned_rule("xyz", world.home.root() / "Docs");
  const std::int64_t second = w.learned_rule("xyz", world.home.root() / "Other");

  const LearnedSwitchReport report = switch_rule(world, first, true);

  ASSERT_TRUE(report.switched);
  EXPECT_TRUE(report.switched->rule.enabled);
  ASSERT_EQ(report.switched->switched_off.size(), 1u);
  EXPECT_EQ(report.switched->switched_off[0].id, second);
}

TEST(RecordEditsSwitchLearnedRule, ARuleThatDoesNotExistIsNothingSwitched) {
  World world;
  Writer w(world);
  w.learned_rule("xyz", world.home.root() / "Docs");

  const LearnedSwitchReport report = switch_rule(world, 999, false);

  EXPECT_FALSE(report.switched);
  EXPECT_EQ(report.id, 999);
}

TEST(RecordEditsSwitchLearnedRule, WithNoRecordNothingIsSwitchedAndNothingIsMade) {
  World world;

  EXPECT_FALSE(switch_rule(world, 1, true).switched);
  EXPECT_FALSE(fs::exists(world.home.data_folder()));
}

TEST(RecordEditsSwitchLearnedRule, ItDoesNotWaitForTheLock) {
  World world;
  Writer w(world);
  const std::int64_t id = w.learned_rule("xyz", world.home.root() / "Docs");
  const std::optional<foldaway::Lock> held = foldaway::Lock::try_take(world.home.lock_path());
  ASSERT_TRUE(held);

  EXPECT_TRUE(switch_rule(world, id, false).switched);
}

TEST(RecordEditsSwitchLearnedRule, ARecordThatCannotBeReadIsAnError) {
  World world;
  make_unreadable(world);

  EXPECT_THROW(switch_rule(world, 1, false), RecordUnreadable);
}

}  // namespace
