// The Record's small saves (the ones that never touch a file), in-process over a real SQLite Record in a temp home
// folder: each is read back through the Record's own reads of the same fact. resolve and Learned rule on/off are
// Record edits an unlocked Session may make; the rest are made inside a locked Session by the commands.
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
using foldaway::Record;
using foldaway::RunKind;
using session_fixture::World;

// A Record with one sort Run whose Moves (from ~/Downloads to ~/Documents) need review.
struct Writer {
  explicit Writer(World& world) : world(world) {
    fs::create_directories(world.home.data_folder());
    database.emplace(world.home.database_path());
  }

  std::vector<std::int64_t> needing_review(const std::vector<std::string>& names) {
    std::vector<foldaway::PlannedMove> moves;
    for (const std::string& name : names) {
      foldaway::PlannedMove m;
      m.original = world.home.downloads() / name;
      m.destination = world.home.root() / "Documents" / name;
      m.rule_name = "Everything";
      moves.push_back(m);
    }
    std::vector<std::int64_t> ids;
    database->start_run(RunKind::sort, now, moves, ids);
    for (std::int64_t id : ids) database->mark_needs_review(id, "the rename gave an unexpected error", now);
    return ids;
  }

  std::int64_t fix_run() {
    std::vector<std::int64_t> ids;
    return database->start_run(RunKind::fix, now, {}, ids);
  }

  World& world;
  std::optional<Database> database;
  Database::Time now = std::chrono::system_clock::now();
};

TEST(RecordSaves, ResolvingAReviewMarksItResolvedAndEndsItsHolds) {
  World world;
  Writer w(world);
  const auto ids = w.needing_review({"a.pdf", "b.pdf"});
  Record record(*w.database);

  record.resolve_review(ids[1], w.now);

  ASSERT_TRUE(record.move_for_review(ids[1]));
  EXPECT_TRUE(record.move_for_review(ids[1])->resolved);
  EXPECT_FALSE(record.move_for_review(ids[0])->resolved);
  for (const auto& hold : record.holds()) EXPECT_EQ(hold.move_id, ids[0]);
}

TEST(RecordSaves, TheBacklogCutoffKeepsTheFirstTimeSavedUntilCleared) {
  World world;
  Writer w(world);
  Record record(*w.database);
  const Database::Time first = w.now - std::chrono::hours(48);

  record.keep_backlog_cutoff(first);
  record.keep_backlog_cutoff(w.now);
  ASSERT_TRUE(record.backlog_cutoff());
  EXPECT_EQ(std::chrono::duration_cast<std::chrono::seconds>(*record.backlog_cutoff() - first).count(), 0);

  record.clear_backlog_cutoff();
  EXPECT_FALSE(record.backlog_cutoff());
  record.clear_backlog_cutoff();
  EXPECT_FALSE(record.backlog_cutoff());
}

TEST(RecordSaves, AddingALearnedRuleTurnsOffTheOtherForItsExtension) {
  World world;
  Writer w(world);
  const std::int64_t run = w.fix_run();
  Record record(*w.database);

  const foldaway::LearnedRuleAdded first = record.add_learned_rule("xyz", world.home.root() / "Docs", run, w.now);
  EXPECT_TRUE(first.switched_off.empty());
  const foldaway::LearnedRuleAdded second = record.add_learned_rule("xyz", world.home.root() / "Other", run, w.now);

  ASSERT_EQ(second.switched_off.size(), 1u);
  EXPECT_EQ(second.switched_off[0].id, first.id);
  const std::vector<foldaway::LearnedRule> enabled = record.enabled_learned_rules();
  ASSERT_EQ(enabled.size(), 1u);
  EXPECT_EQ(enabled[0].id, second.id);
  EXPECT_EQ(enabled[0].destination, world.home.root() / "Other");
  EXPECT_EQ(enabled[0].created_by_run, run);
}

TEST(RecordSaves, SwitchingALearnedRuleGivesItAsItNowIsOrNothingForNoSuchRule) {
  World world;
  Writer w(world);
  const std::int64_t run = w.fix_run();
  Record record(*w.database);
  const std::int64_t first = record.add_learned_rule("xyz", world.home.root() / "Docs", run, w.now).id;
  const std::int64_t second = record.add_learned_rule("xyz", world.home.root() / "Other", run, w.now).id;

  const std::optional<foldaway::LearnedRuleSwitched> on = record.switch_learned_rule(first, true);

  ASSERT_TRUE(on);
  EXPECT_EQ(on->rule.id, first);
  EXPECT_TRUE(on->rule.enabled);
  ASSERT_EQ(on->switched_off.size(), 1u);
  EXPECT_EQ(on->switched_off[0].id, second);
  const std::optional<foldaway::LearnedRuleSwitched> off = record.switch_learned_rule(first, false);
  ASSERT_TRUE(off);
  EXPECT_FALSE(off->rule.enabled);
  EXPECT_TRUE(off->switched_off.empty());
  EXPECT_TRUE(record.enabled_learned_rules().empty());
  EXPECT_FALSE(record.switch_learned_rule(999, true));
}

TEST(RecordSaves, TheLastErrorIsSavedAsItsLinesAndForgottenWithNoLines) {
  World world;
  Writer w(world);
  Record record(*w.database);

  record.save_last_error({"Source folder ~/Downloads cannot be read: Permission denied", "second line"}, w.now);
  ASSERT_TRUE(record.status().last_error);
  EXPECT_EQ(record.status().last_error->lines,
            (std::vector<std::string>{"Source folder ~/Downloads cannot be read: Permission denied", "second line"}));

  record.save_last_error({}, w.now);
  EXPECT_FALSE(record.status().last_error);
}

TEST(RecordSaves, AnUnlockedSessionMakesTheRecordEdits) {
  World world;
  std::int64_t move = 0;
  std::int64_t rule = 0;
  {
    Writer w(world);
    move = w.needing_review({"a.pdf"})[0];
    rule = Record(*w.database).add_learned_rule("xyz", world.home.root() / "Docs", w.fix_run(), w.now).id;
  }

  const std::optional<foldaway::UnlockedSession> session = foldaway::UnlockedSession::open(world.home.root());
  ASSERT_TRUE(session);
  session->record().resolve_review(move, std::chrono::system_clock::now());
  ASSERT_TRUE(session->record().switch_learned_rule(rule, false));

  EXPECT_TRUE(session->record().move_for_review(move)->resolved);
  EXPECT_TRUE(session->record().enabled_learned_rules().empty());
}

}  // namespace
