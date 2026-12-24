// Looking (status, log, rules learned), in-process: each command opens an unlocked Session in a temp home folder and
// returns a report; these tests check the report's values. The exact text the CLI renders is proven by the binary
// tests (status_test, receipt_test, fix_test).
#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "database.hpp"
#include "journal.hpp"
#include "looking.hpp"
#include "service_check.hpp"
#include "session_fixture.hpp"

namespace {
namespace fs = std::filesystem;
using foldaway::Database;
using foldaway::RecordUnreadable;
using foldaway::ServiceState;
using session_fixture::World;

// Stand-ins for launchctl: true exits 0 (the job is loaded), false exits 1 (cannot tell).
constexpr const char* kLoaded = "/usr/bin/true";
constexpr const char* kCannotTell = "/usr/bin/false";

// Writes a Record in the home folder as the commands that change files would have left it.
struct Writer {
  explicit Writer(World& world) : world(world) {
    fs::create_directories(world.home.data_folder());
    database.emplace(world.home.database_path());
  }

  // A finished sort Run that moved each named file from ~/Downloads to ~/Documents. Returns the Run's id.
  std::int64_t sort_run(const std::vector<std::string>& names) {
    std::vector<foldaway::PlannedMove> moves;
    for (const std::string& name : names) {
      foldaway::PlannedMove m;
      m.original = world.home.downloads() / name;
      m.destination = world.home.root() / "Documents" / name;
      m.rule_name = "Everything";
      moves.push_back(m);
    }
    std::vector<std::int64_t> ids;
    const std::int64_t run = database->start_run(foldaway::RunKind::sort, now, moves, ids);
    for (std::int64_t id : ids) database->mark_done(id, now);
    database->finish_run(run, now, {});
    return run;
  }

  // A finished sort Run that moved each named file, by the Rule named with it, from ~/Downloads to ~/Documents.
  // Returns the Run's id.
  std::int64_t sort_run_by_rule(const std::vector<std::pair<std::string, std::string>>& names_and_rules) {
    std::vector<foldaway::PlannedMove> moves;
    for (const auto& [name, rule] : names_and_rules) {
      foldaway::PlannedMove m;
      m.original = world.home.downloads() / name;
      m.destination = world.home.root() / "Documents" / name;
      m.rule_name = rule;
      moves.push_back(m);
    }
    std::vector<std::int64_t> ids;
    const std::int64_t run = database->start_run(foldaway::RunKind::sort, now, moves, ids);
    for (std::int64_t id : ids) database->mark_done(id, now);
    database->finish_run(run, now, {});
    return run;
  }

  // A Learned rule added by a fix Run of its own. Returns the rule's id.
  std::int64_t learned_rule(const std::string& extension, const fs::path& destination) {
    std::vector<std::int64_t> ids;
    const std::int64_t run = database->start_run(foldaway::RunKind::fix, now, {}, ids);
    std::vector<foldaway::LearnedRule> switched_off;
    return database->add_learned_rule(extension, destination, run, now, switched_off);
  }

  void make_rules_file(const std::string& text = "") {
    fs::create_directories(world.home.rules_path().parent_path());
    std::ofstream(world.home.rules_path()) << text;
  }

  World& world;
  std::optional<Database> database;
  Database::Time now = std::chrono::system_clock::now();
};

void make_unreadable(World& world) {
  fs::create_directories(world.home.data_folder());
  std::ofstream(world.home.database_path()) << "this is not a database, but it is long enough to look like one....";
}

TEST(LookingStatus, WithNoRecordTheReportIsEmptyAndNothingIsMade) {
  World world;

  const foldaway::StatusReport report = foldaway::looking::status(world.home.root(), kLoaded);

  EXPECT_EQ(report.timer, ServiceState::loaded);
  ASSERT_TRUE(report.no_rules_file);
  EXPECT_EQ(*report.no_rules_file, world.home.rules_path());
  EXPECT_FALSE(report.record.last_run);
  EXPECT_FALSE(report.record.last_error);
  EXPECT_TRUE(report.record.needs_review.empty());
  EXPECT_FALSE(report.record.backlog_cutoff);
  EXPECT_FALSE(report.has_record);
  EXPECT_FALSE(fs::exists(world.home.data_folder()));
}

TEST(LookingStatus, ARecordWithNoRunsYetIsToldApartFromNoRecord) {
  World world;
  Writer w(world);

  const foldaway::StatusReport report = foldaway::looking::status(world.home.root(), kLoaded);

  EXPECT_TRUE(report.has_record);
  EXPECT_FALSE(report.record.last_run);
}

TEST(LookingStatus, TheReportHoldsTheRecordsFacts) {
  World world;
  Writer w(world);
  const std::int64_t run = w.sort_run({"a.pdf", "b.pdf"});
  w.database->record_last_error({"Source folder ~/Gone cannot be read"}, w.now);
  w.database->keep_backlog_cutoff(w.now);

  const foldaway::StatusReport report = foldaway::looking::status(world.home.root(), kLoaded);

  ASSERT_TRUE(report.record.last_run);
  EXPECT_EQ(report.record.last_run->id, run);
  EXPECT_EQ(report.record.last_run->moved, 2);
  ASSERT_TRUE(report.record.last_error);
  EXPECT_EQ(report.record.last_error->lines, std::vector<std::string>{"Source folder ~/Gone cannot be read"});
  EXPECT_TRUE(report.record.backlog_cutoff);
}

TEST(LookingStatus, AMissingRulesFileIsLeftOutWhenTheLastErrorAlreadySaysSo) {
  World world;
  Writer w(world);
  w.database->record_last_error({"No rules file yet at ~/.config/foldaway/rules.toml, so nothing was tidied."},
                                w.now);

  const foldaway::StatusReport report = foldaway::looking::status(world.home.root(), kLoaded);

  EXPECT_FALSE(report.no_rules_file);
}

TEST(LookingStatus, WithARulesFileThereIsNoRulesFact) {
  World world;
  Writer w(world);
  w.make_rules_file();

  const foldaway::StatusReport report = foldaway::looking::status(world.home.root(), kLoaded);

  EXPECT_FALSE(report.no_rules_file);
}

TEST(LookingStatus, TheTimerIsWhatLaunchctlSays) {
  World world;

  EXPECT_EQ(foldaway::looking::status(world.home.root(), kCannotTell).timer, ServiceState::unknown);
}

TEST(LookingStatus, ARecordThatCannotBeReadIsAnError) {
  World world;
  make_unreadable(world);

  EXPECT_THROW(foldaway::looking::status(world.home.root(), kLoaded), RecordUnreadable);
}

TEST(LookingLog, WithNoRecordThereAreNoReceiptsAndNothingIsMade) {
  World world;

  EXPECT_TRUE(foldaway::looking::log(world.home.root()).receipts.empty());
  EXPECT_FALSE(fs::exists(world.home.data_folder()));
}

TEST(LookingLog, TheReceiptsComeNewestFirst) {
  World world;
  Writer w(world);
  const std::int64_t first = w.sort_run({"a.pdf"});
  const std::int64_t second = w.sort_run({"b.pdf", "c.pdf"});

  const foldaway::LogReport report = foldaway::looking::log(world.home.root());

  ASSERT_EQ(report.receipts.size(), 2u);
  EXPECT_EQ(report.receipts[0].id, second);
  EXPECT_EQ(report.receipts[0].moved, 2);
  EXPECT_EQ(report.receipts[1].id, first);
}

// Each group's Rule name, in the order the Receipt lists them.
std::vector<std::string> group_rules(const foldaway::ReceiptFacts& receipt) {
  std::vector<std::string> names;
  for (const foldaway::ReceiptFacts::Group& g : receipt.groups) names.push_back(g.rule_name);
  return names;
}

TEST(LookingLog, GroupsFollowTheRulesFileThenLearnedRulesByNumberThenRulesNoLongerThere) {
  World world;
  Writer w(world);
  const std::int64_t older = w.learned_rule("xyz", world.home.root() / "Documents");
  const std::int64_t newer = w.learned_rule("abc", world.home.root() / "Documents");
  const std::string older_name = "Learned rule " + std::to_string(older) + " (.xyz)";
  const std::string newer_name = "Learned rule " + std::to_string(newer) + " (.abc)";
  // Planned in an order that is neither the rules file's nor alphabetical.
  w.sort_run_by_rule({{"old.txt", "Gone"},
                      {"a.abc", newer_name},
                      {"Zoom.pdf", "Apple"},
                      {"b.xyz", older_name},
                      {"c.png", "Zebra"},
                      {"apple.pdf", "Apple"},
                      {"d.doc", "Also gone"}});
  w.make_rules_file(R"(
[[rule]]
name = "Zebra"
destination = "~/Documents"
extensions = ["png"]

[[rule]]
name = "Apple"
destination = "~/Documents"
extensions = ["pdf"]
)");

  const foldaway::LogReport report = foldaway::looking::log(world.home.root());

  ASSERT_EQ(report.receipts.size(), 1u);
  EXPECT_EQ(group_rules(report.receipts[0]),
            (std::vector<std::string>{"Zebra", "Apple", older_name, newer_name, "Gone", "Also gone"}));
  // Within a group, files come letter case ignored.
  const foldaway::ReceiptFacts::Group& apple = report.receipts[0].groups[1];
  ASSERT_EQ(apple.moves.size(), 2u);
  EXPECT_EQ(apple.moves[0].original.filename(), "apple.pdf");
  EXPECT_EQ(apple.moves[1].original.filename(), "Zoom.pdf");
}

TEST(LookingLog, WithinAGroupEachSourceFoldersFilesStayTogether) {
  World world;
  Writer w(world);
  std::vector<foldaway::PlannedMove> moves;
  for (const fs::path& from : {world.home.downloads() / "b.pdf", world.home.root() / "Desktop" / "C.pdf",
                               world.home.downloads() / "D.pdf", world.home.root() / "Desktop" / "a.pdf"}) {
    foldaway::PlannedMove m;
    m.original = from;
    m.destination = world.home.root() / "Documents" / from.filename();
    m.rule_name = "PDFs";
    moves.push_back(m);
  }
  std::vector<std::int64_t> ids;
  const std::int64_t run = w.database->start_run(foldaway::RunKind::sort, w.now, moves, ids);
  for (std::int64_t id : ids) w.database->mark_done(id, w.now);
  w.database->finish_run(run, w.now, {});

  const foldaway::LogReport report = foldaway::looking::log(world.home.root());

  ASSERT_EQ(report.receipts.size(), 1u);
  ASSERT_EQ(report.receipts[0].groups.size(), 1u);
  std::vector<fs::path> listed;
  for (const foldaway::MoveRecord& m : report.receipts[0].groups[0].moves) listed.push_back(m.original);
  EXPECT_EQ(listed, (std::vector<fs::path>{world.home.downloads() / "b.pdf", world.home.downloads() / "D.pdf",
                                           world.home.root() / "Desktop" / "a.pdf",
                                           world.home.root() / "Desktop" / "C.pdf"}));
}

TEST(LookingLog, WithNoRulesFileEveryRuleButTheLearnedOnesHasLeftIt) {
  World world;
  Writer w(world);
  const std::int64_t learned = w.learned_rule("xyz", world.home.root() / "Documents");
  const std::string learned_name = "Learned rule " + std::to_string(learned) + " (.xyz)";
  w.sort_run_by_rule({{"a.pdf", "PDFs"}, {"b.xyz", learned_name}, {"c.png", "Images"}});

  const foldaway::LogReport report = foldaway::looking::log(world.home.root());

  ASSERT_EQ(report.receipts.size(), 1u);
  EXPECT_EQ(group_rules(report.receipts[0]), (std::vector<std::string>{learned_name, "PDFs", "Images"}));
  EXPECT_FALSE(fs::exists(world.home.rules_path()));
}

TEST(LookingLog, ARecordThatCannotBeReadIsAnError) {
  World world;
  make_unreadable(world);

  EXPECT_THROW(foldaway::looking::log(world.home.root()), RecordUnreadable);
}

TEST(LookingLearnedRules, WithNoRecordThereAreNoneAndNothingIsMade) {
  World world;

  EXPECT_TRUE(foldaway::looking::learned_rules(world.home.root()).rules.empty());
  EXPECT_FALSE(fs::exists(world.home.data_folder()));
}

TEST(LookingLearnedRules, EveryLearnedRuleIsListedOldestFirstOnOrOff) {
  World world;
  Writer w(world);
  const std::int64_t xyz = w.learned_rule("xyz", world.home.root() / "Docs");
  const std::int64_t xyz_again = w.learned_rule("xyz", world.home.root() / "Other");

  const foldaway::LearnedRulesReport report = foldaway::looking::learned_rules(world.home.root());

  ASSERT_EQ(report.rules.size(), 2u);
  EXPECT_EQ(report.rules[0].id, xyz);
  EXPECT_FALSE(report.rules[0].enabled);
  EXPECT_EQ(report.rules[1].id, xyz_again);
  EXPECT_TRUE(report.rules[1].enabled);
  EXPECT_EQ(report.rules[1].destination, world.home.root() / "Other");
}

TEST(LookingLearnedRules, ARecordThatCannotBeReadIsAnError) {
  World world;
  make_unreadable(world);

  EXPECT_THROW(foldaway::looking::learned_rules(world.home.root()), RecordUnreadable);
}

}  // namespace
