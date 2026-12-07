// The Rules module, in-process: each purpose's missing-file policy, the problem order, foldaway's own data folder and
// the Learned rules last.
#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "database.hpp"
#include "journal.hpp"
#include "paths.hpp"
#include "rules.hpp"
#include "session_fixture.hpp"

namespace {
namespace fs = std::filesystem;
using foldaway::Rules;
using foldaway::RulesNotice;
using foldaway::RulesPurpose;
using session_fixture::World;

std::string read_file(const fs::path& path) {
  std::ifstream in(path);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

std::vector<std::string> rule_names(const Rules& rules) {
  std::vector<std::string> names;
  for (const foldaway::Rule& rule : rules.file().rules) names.push_back(rule.name);
  return names;
}

// A database in the home's data folder holding a Learned rule for each extension (a fix Run adds each one); those
// named in off are switched off.
void add_learned_rules(World& world, const std::vector<std::string>& extensions,
                       const std::vector<std::string>& off = {}) {
  fs::create_directories(world.home.data_folder());
  foldaway::Database database(world.home.database_path());
  std::vector<std::int64_t> ids;
  const std::int64_t run = database.start_run(foldaway::RunKind::fix, std::chrono::system_clock::now(), {}, ids);
  for (const std::string& extension : extensions) {
    std::vector<foldaway::LearnedRule> switched;
    const std::int64_t id = database.add_learned_rule(extension, world.home.root() / "Docs", run,
                                                      std::chrono::system_clock::now(), switched);
    for (const std::string& o : off) {
      if (o == extension) database.switch_learned_rule(id, false, switched);
    }
  }
}

constexpr const char* kOneRule = R"(sources = ["~/Downloads"]

[[rule]]
name = "PDFs"
destination = "~/Documents"
extensions = ["pdf"]
)";

TEST(Rules, ARunWithNoRulesFileRefusesAndMakesNothing) {
  World world;

  const Rules rules = Rules::read(world.home.root(), RulesPurpose::run);

  EXPECT_FALSE(rules.usable());
  ASSERT_EQ(rules.problems().size(), 1u);
  EXPECT_EQ(rules.problems()[0], "No rules file yet at " + world.home.rules_path().string() +
                                     ". Run \"foldaway rules check\" to create the default one, and \"foldaway run "
                                     "--dry-run\" to see what it would move.");
  EXPECT_FALSE(fs::exists(world.home.rules_path()));
  EXPECT_FALSE(fs::exists(world.home.data_folder()));
}

TEST(Rules, AFixWithNoRulesFileRefusesTooAndMakesNothing) {
  World world;

  const Rules rules = Rules::read(world.home.root(), RulesPurpose::fix);

  EXPECT_FALSE(rules.usable());
  EXPECT_EQ(rules.problems().size(), 1u);
  EXPECT_FALSE(fs::exists(world.home.rules_path()));
}

TEST(Rules, ARulesFileThatIsABrokenLinkIsBrokenNotMissing) {
  World world;
  fs::create_directories(world.home.rules_path().parent_path());
  fs::create_symlink(world.home.root() / "nowhere.toml", world.home.rules_path());

  const Rules rules = Rules::read(world.home.root(), RulesPurpose::preview);

  EXPECT_FALSE(rules.usable());
  EXPECT_TRUE(rules.notices().empty());
  ASSERT_EQ(rules.problems().size(), 2u);
  EXPECT_EQ(rules.problems()[0], world.home.rules_path().string() + ": the rules file does not exist");
  EXPECT_EQ(rules.problems()[1], "1 problem found in " + world.home.rules_path().string());
}

TEST(Rules, APreviewWithNoRulesFileUsesTheDefaultRulesInMemoryAndWritesNothing) {
  World world;

  const Rules rules = Rules::read(world.home.root(), RulesPurpose::preview);

  ASSERT_TRUE(rules.usable());
  ASSERT_EQ(rules.notices().size(), 1u);
  EXPECT_EQ(rules.notices()[0].kind, RulesNotice::Kind::using_default_rules);
  EXPECT_EQ(rules.notices()[0].path, world.home.rules_path());
  EXPECT_FALSE(rules.file().rules.empty());
  EXPECT_EQ(rules.file().sources, std::vector<fs::path>{world.home.downloads()});
  EXPECT_FALSE(fs::exists(world.home.rules_path()));
  EXPECT_FALSE(fs::exists(world.home.data_folder()));
}

TEST(Rules, CheckAndSetupMakeTheDefaultRulesFileWhenThereIsNone) {
  for (const RulesPurpose purpose : {RulesPurpose::check, RulesPurpose::setup}) {
    World world;

    const Rules rules = Rules::read(world.home.root(), purpose);

    ASSERT_TRUE(rules.usable());
    ASSERT_EQ(rules.notices().size(), 1u);
    EXPECT_EQ(rules.notices()[0].kind, RulesNotice::Kind::created_default_file);
    EXPECT_EQ(read_file(world.home.rules_path()), foldaway::default_rules_text());
  }
}

TEST(Rules, CheckAndSetupNeverReplaceARulesFile) {
  for (const RulesPurpose purpose : {RulesPurpose::check, RulesPurpose::setup}) {
    World world;
    world.home.write_rules(kOneRule);

    const Rules rules = Rules::read(world.home.root(), purpose);

    EXPECT_TRUE(rules.notices().empty());
    EXPECT_EQ(rule_names(rules), std::vector<std::string>{"PDFs"});
    EXPECT_EQ(read_file(world.home.rules_path()), kOneRule);
  }
}

TEST(Rules, AUsableRulesFileHasItsRulesInFileOrder) {
  World world;
  world.home.write_rules(std::string(kOneRule) + "\n[[rule]]\nname = \"Images\"\ndestination = \"~/Pictures\"\n"
                                                 "extensions = [\"png\"]\n");

  const Rules rules = Rules::read(world.home.root(), RulesPurpose::run);

  ASSERT_TRUE(rules.usable());
  EXPECT_EQ(rule_names(rules), (std::vector<std::string>{"PDFs", "Images"}));
  for (const foldaway::Rule& rule : rules.file().rules) EXPECT_FALSE(rule.learned_id);
}

TEST(Rules, ProblemsComeBackAsLinesNamingTheFileLineAndRuleThenACount) {
  World world;
  world.home.write_rules(R"(sources = ["~/Downloads"]

[[rule]]
name = "First"
extensions = ["pdf"]

[[rule]]
name = "Second"
destination = "~/Documents"
extensions = [".png"]
)");
  const std::string path = world.home.rules_path().string();

  const Rules rules = Rules::read(world.home.root(), RulesPurpose::run);

  EXPECT_FALSE(rules.usable());
  EXPECT_EQ(rules.problems(), (std::vector<std::string>{
                                  path + ":3: Rule \"First\": this Rule has no destination",
                                  path + ":10: Rule \"Second\": extension \".png\" must be written without the "
                                         "leading dot",
                                  "2 problems found in " + path,
                              }));
}

// Check also reports a destination in foldaway's own data folder, merged with Config's problems in line order.
TEST(Rules, CheckReportsADestinationInTheDataFolderInLineOrder) {
  World world;
  fs::create_directories(world.home.data_folder());
  world.home.write_rules(R"(sources = ["~/Downloads"]

[[rule]]
name = "Mine"
destination = "~/Library/Application Support/Foldaway/inside"

[[rule]]
name = "Bad"
extensions = ["pdf"]
)");
  const std::string path = world.home.rules_path().string();

  const Rules rules = Rules::read(world.home.root(), RulesPurpose::check);

  EXPECT_EQ(rules.problems(),
            (std::vector<std::string>{
                path + ":5: Rule \"Mine\": the destination \"~/Library/Application Support/Foldaway/inside\" is in "
                       "foldaway's own data folder (~/Library/Application Support/Foldaway), where nothing may be "
                       "moved",
                path + ":7: Rule \"Bad\": this Rule has no destination",
                "2 problems found in " + path,
            }));
}

TEST(Rules, ARunDoesNotLookForADestinationInTheDataFolder) {
  World world;
  fs::create_directories(world.home.data_folder());
  world.home.write_rules(R"(sources = ["~/Downloads"]

[[rule]]
name = "Mine"
destination = "~/Library/Application Support/Foldaway/inside"
)");

  EXPECT_TRUE(Rules::read(world.home.root(), RulesPurpose::run).usable());
}

TEST(Rules, TheDataFolderIsLeftOutOfTheSourceFoldersByAnySpelling) {
  World world;
  fs::create_directories(world.home.data_folder());
  fs::create_symlink(world.home.data_folder(), world.home.root() / "Shortcut");
  world.home.write_rules(R"(sources = ["~/Downloads", "~/Shortcut", "~/Library/Application Support/Foldaway/"]

[[rule]]
name = "PDFs"
destination = "~/Documents"
)");

  for (const RulesPurpose purpose :
       {RulesPurpose::run, RulesPurpose::fix, RulesPurpose::preview, RulesPurpose::setup}) {
    Rules rules = Rules::read(world.home.root(), purpose);

    const std::vector<RulesNotice> left_out = rules.leave_out_own_data_folder(world.filesystem);

    ASSERT_EQ(left_out.size(), 2u);
    EXPECT_EQ(left_out[0].kind, RulesNotice::Kind::data_folder_left_out);
    EXPECT_EQ(left_out[0].path, world.home.root() / "Shortcut");
    EXPECT_EQ(left_out[1].path, world.home.root() / "Library/Application Support/Foldaway/");
    EXPECT_EQ(rules.file().sources, std::vector<fs::path>{world.home.downloads()});
  }
}

// `rules check` lists every Source folder as written, as it always has.
TEST(Rules, CheckLeavesNoSourceFolderOut) {
  World world;
  fs::create_directories(world.home.data_folder());
  world.home.write_rules(R"(sources = ["~/Downloads", "~/Library/Application Support/Foldaway"]

[[rule]]
name = "PDFs"
destination = "~/Documents"
)");
  Rules rules = Rules::read(world.home.root(), RulesPurpose::check);

  EXPECT_TRUE(rules.leave_out_own_data_folder(world.filesystem).empty());
  EXPECT_EQ(rules.file().sources.size(), 2u);
}

TEST(Rules, WithNoDataFolderYetNothingIsLeftOut) {
  World world;
  world.home.write_rules(kOneRule);
  Rules rules = Rules::read(world.home.root(), RulesPurpose::run);

  EXPECT_TRUE(rules.leave_out_own_data_folder(world.filesystem).empty());
  EXPECT_EQ(rules.file().sources, std::vector<fs::path>{world.home.downloads()});
}

TEST(Rules, EnabledLearnedRulesComeLastAndAreTagged) {
  World world;
  world.home.write_rules(kOneRule);
  add_learned_rules(world, {"xyz", "abc", "off"}, {"off"});

  for (const RulesPurpose purpose : {RulesPurpose::run, RulesPurpose::preview, RulesPurpose::setup}) {
    Rules rules = Rules::read(world.home.root(), purpose);
    foldaway::Database database(world.home.database_path());

    rules.add_learned_rules(database);

    EXPECT_EQ(rule_names(rules),
              (std::vector<std::string>{"PDFs", "Learned rule 1 (.xyz)", "Learned rule 2 (.abc)"}));
    const std::vector<foldaway::Rule>& all = rules.file().rules;
    EXPECT_FALSE(all[0].learned_id);
    EXPECT_EQ(all[1].learned_id, 1);
    EXPECT_EQ(all[2].learned_id, 2);
    EXPECT_EQ(all[1].extensions, std::vector<std::string>{"xyz"});
    EXPECT_EQ(all[1].destination, world.home.root() / "Docs");
    EXPECT_FALSE(all[1].idle_hours);
  }
}

TEST(Rules, CheckAndFixAddNoLearnedRules) {
  World world;
  world.home.write_rules(kOneRule);
  add_learned_rules(world, {"xyz"});

  for (const RulesPurpose purpose : {RulesPurpose::check, RulesPurpose::fix}) {
    Rules rules = Rules::read(world.home.root(), purpose);
    foldaway::Database database(world.home.database_path());

    rules.add_learned_rules(database);

    EXPECT_EQ(rule_names(rules), std::vector<std::string>{"PDFs"});
  }
}

}  // namespace
