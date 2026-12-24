// The TUI, by its keys and its screen. tui_screen.hpp says how these tests work.
#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#include "tui_screen.hpp"

namespace {
using namespace std::chrono_literals;
using foldaway::MoveRecord;
using foldaway::MoveState;
using foldaway::ReceiptFacts;
using foldaway::RunKind;
using foldaway::RunState;
using foldaway::tui::Reports;
using foldaway::tui::Start;
using ftxui::Event;
using tui_screen::Tui;

const std::string kHome = "/Users/me";

MoveRecord move_of(std::int64_t id, const std::string& name, MoveState state = MoveState::done) {
  MoveRecord m;
  m.id = id;
  m.original = kHome + "/Downloads/" + name;
  m.destination = kHome + "/Documents/" + name;
  m.rule_name = "Papers";
  m.state = state;
  return m;
}

// A finished sort Run that moved each named file by the Rule "Papers".
ReceiptFacts run_of(std::int64_t id, const std::vector<std::string>& names) {
  ReceiptFacts run;
  run.id = id;
  run.state = RunState::finished;
  run.started_at = foldaway::Time{std::chrono::seconds{1'799'900'000 + id * 60}};
  ReceiptFacts::Group group{"Papers", kHome + "/Documents", {}};
  for (const std::string& name : names) group.moves.push_back(move_of(id * 100, name));
  run.moved = static_cast<std::int64_t>(names.size());
  run.groups.push_back(group);
  run.undoable = true;
  return run;
}

Reports reports_of(std::vector<ReceiptFacts> receipts) {
  Reports reports;
  reports.status.has_record = true;
  reports.status.timer = foldaway::ServiceState::loaded;
  reports.log.receipts = std::move(receipts);
  return reports;
}

TEST(TuiHome, ShowsTheFactsStatusGives) {
  Tui tui;
  Reports reports = reports_of({});
  foldaway::StatusFacts::LastRun last;
  last.id = 7;
  last.moved = 3;
  reports.status.record.last_run = last;
  tui.loads(reports);

  EXPECT_TRUE(tui.shows("Timer: loaded")) << tui.screen();
  EXPECT_TRUE(tui.shows("Last Run: Run 7, sort")) << tui.screen();
  EXPECT_TRUE(tui.shows("moved 3 files")) << tui.screen();
  EXPECT_TRUE(tui.shows("Last error: none")) << tui.screen();
  EXPECT_TRUE(tui.shows("Needs review: none")) << tui.screen();
}

TEST(TuiHome, ArrowsReachTheLinesThatDoNotFit) {
  Tui tui;
  tui.height = 12;
  Reports reports = reports_of({});
  for (int i = 1; i <= 30; ++i) {
    const std::string name = "f" + std::to_string(i) + ".pdf";
    reports.status.record.needs_review.push_back(move_of(i, name, MoveState::needs_review));
  }
  tui.loads(reports);
  EXPECT_TRUE(tui.shows("Timer:")) << tui.screen();
  EXPECT_FALSE(tui.shows("f30.pdf")) << tui.screen();

  for (int i = 0; i < 60; ++i) tui.press(Event::ArrowDown);
  EXPECT_TRUE(tui.shows("f30.pdf")) << tui.screen();

  // Pressing past the end is forgotten: one step up leaves the last line at once.
  for (int i = 0; i < 60; ++i) tui.press(Event::ArrowUp);
  EXPECT_TRUE(tui.shows("Timer:")) << tui.screen();
}

TEST(TuiTabs, SwitchWithTabShiftTabAndTheNumbers) {
  Tui tui;
  tui.loads(reports_of({run_of(1, {"a.pdf"})}));
  const auto on_home = [&] { return tui.shows("Timer:"); };
  EXPECT_TRUE(tui.shows("1 Home")) << tui.screen();
  EXPECT_TRUE(tui.shows("2 Receipts")) << tui.screen();

  EXPECT_TRUE(on_home());
  tui.press(Event::Tab);
  EXPECT_FALSE(on_home());
  tui.press(Event::Tab);
  EXPECT_TRUE(on_home());
  tui.press(Event::TabReverse);
  EXPECT_FALSE(on_home());
  tui.press("1");
  EXPECT_TRUE(on_home());
  tui.press("2");
  EXPECT_FALSE(on_home());
}

// Tabs that later tickets build are left out, not shown empty.
TEST(TuiTabs, OnlyTheTabsThatExistAreShown) {
  Tui tui;
  tui.loads(reports_of({run_of(1, {"a.pdf"})}));

  EXPECT_FALSE(tui.shows("3 ")) << tui.lines()[1];
  tui.press("3");
  EXPECT_TRUE(tui.shows("Timer:")) << tui.screen();
}

TEST(TuiReceipts, ListsEveryRunNewestFirstWithTheChosenOneInFullBelow) {
  Tui tui;
  tui.loads(reports_of({run_of(12, {"new.pdf"}), run_of(11, {"old.pdf"})}));
  tui.press("2");

  const std::string screen = tui.screen();
  EXPECT_LT(screen.find("Run 12"), screen.find("Run 11")) << screen;
  EXPECT_TRUE(tui.shows("~/Downloads/new.pdf -> ~/Documents/new.pdf")) << screen;
  EXPECT_FALSE(tui.shows("old.pdf")) << screen;

  tui.press("j");
  EXPECT_TRUE(tui.shows("~/Downloads/old.pdf -> ~/Documents/old.pdf")) << tui.screen();
  EXPECT_FALSE(tui.shows("new.pdf")) << tui.screen();
  tui.press("k");
  EXPECT_TRUE(tui.shows("new.pdf")) << tui.screen();
}

TEST(TuiReceipts, AReceiptSaysAsMuchAsLogFull) {
  Tui tui;
  ReceiptFacts run = run_of(5, {"a.pdf", "b.pdf"});
  run.groups[0].moves[1].state = MoveState::undone;
  run.groups[0].moves[1].put_back_by = 6;
  run.put_back = 1;
  run.left_alone.push_back({"not idle yet", 2, {"c.pdf", "d.pdf"}});
  run.needs_review.push_back(move_of(77, "e.pdf", MoveState::needs_review));
  tui.loads(reports_of({run}));
  tui.press("2");

  // In log --full's order.
  std::size_t from = 0;
  for (const char* text : {"Run 5, sort", "moved 2 files, left 2 items alone",
                           "Rule \"Papers\", 2 files to ~/Documents:",
                           "~/Downloads/a.pdf -> ~/Documents/a.pdf",
                           "~/Downloads/b.pdf -> ~/Documents/b.pdf (put back by Run 6)", "Left alone:",
                           "not idle yet: 2 (c.pdf, d.pdf)", "Needs review: 1 file", "~/Downloads/e.pdf"}) {
    const std::size_t at = tui.screen().find(text, from);
    ASSERT_NE(at, std::string::npos) << text << "\n" << tui.screen();
    from = at;
  }
}

TEST(TuiReceipts, StepsIntoTheReceiptToReadWhatDoesNotFit) {
  Tui tui;
  std::vector<std::string> names;
  for (int i = 1; i <= 40; ++i) names.push_back("f" + std::to_string(i) + ".pdf");
  tui.loads(reports_of({run_of(2, names), run_of(1, {"old.pdf"})}));
  tui.press("2");
  EXPECT_FALSE(tui.shows("f40.pdf")) << tui.screen();

  tui.press(Event::ArrowRight);
  for (int i = 0; i < 60; ++i) tui.press("j");
  EXPECT_TRUE(tui.shows("f40.pdf")) << tui.screen();

  // Back in the list, the arrows choose a Run again.
  tui.press(Event::Escape);
  tui.press("j");
  EXPECT_TRUE(tui.shows("old.pdf")) << tui.screen();
}

TEST(TuiReceipts, ALineTooLongForTheWindowGoesOnBelowSoNothingIsLost) {
  Tui tui;
  tui.width = 80;
  const std::string name = "a-long-file-name-that-takes-up-most-of-a-row.pdf";
  tui.loads(reports_of({run_of(1, {name})}));
  tui.press("2");

  EXPECT_TRUE(tui.shows("~/Downloads/" + name)) << tui.screen();
  EXPECT_TRUE(tui.shows("~/Documents/" + name)) << tui.screen();
}

// Each of these characters is two columns wide, and there is no space to fold at.
TEST(TuiReceipts, ANameWiderThanTheWindowIsFoldedBetweenItsCharacters) {
  Tui tui;
  tui.width = 80;
  std::string name;
  for (int i = 0; i < 50; ++i) name += "漢";
  tui.loads(reports_of({run_of(1, {name + ".pdf"})}));
  tui.press("2");

  const std::string screen = tui.screen();
  std::size_t shown = 0;
  for (std::size_t at = screen.find("漢"); at != std::string::npos; at = screen.find("漢", at + 1)) ++shown;
  EXPECT_EQ(shown, 100u) << screen;  // all 50, in the original path and in the destination
}

TEST(TuiReceipts, SayWhenThereAreNone) {
  Tui tui;
  tui.loads(reports_of({}));
  tui.press("2");
  tui.press("j");

  EXPECT_TRUE(tui.shows("No Receipts yet: no Run has moved a file.")) << tui.screen();
}

TEST(TuiReceipts, TheChosenRunStaysChosenWhenANewerOneArrives) {
  Tui tui;
  tui.loads(reports_of({run_of(3, {"three.pdf"}), run_of(2, {"two.pdf"}), run_of(1, {"one.pdf"})}));
  tui.press("2j");
  ASSERT_TRUE(tui.shows("two.pdf")) << tui.screen();

  tui.loads(reports_of({run_of(4, {"four.pdf"}), run_of(3, {"three.pdf"}), run_of(2, {"two.pdf"}),
                        run_of(1, {"one.pdf"})}));

  EXPECT_TRUE(tui.shows("Run 4")) << tui.screen();
  EXPECT_TRUE(tui.shows("two.pdf")) << tui.screen();
  EXPECT_FALSE(tui.shows("four.pdf")) << tui.screen();
}

// Lines above the chosen one can come and go: the choice follows the words, not the row.
TEST(TuiReceipts, TheChosenLineStaysOnTheSameFileWhenLinesAreAddedAboveIt) {
  Tui tui;
  tui.loads(reports_of({run_of(1, {"b.pdf", "c.pdf"})}));
  tui.press("2ljj");
  ASSERT_NE(tui.line_with("~/Downloads/b.pdf").find("▸"), std::string::npos) << tui.screen();

  tui.loads(reports_of({run_of(1, {"a.pdf", "b.pdf", "c.pdf"})}));

  EXPECT_NE(tui.line_with("~/Downloads/b.pdf").find("▸"), std::string::npos) << tui.screen();
}

// Nobody has moved the choice yet, but it is a Run they may be reading.
TEST(TuiReceipts, TheFirstRunShownStaysChosenToo) {
  Tui tui;
  tui.loads(reports_of({run_of(1, {"one.pdf"})}));
  tui.press("2");
  tui.loads(reports_of({run_of(2, {"two.pdf"}), run_of(1, {"one.pdf"})}));

  EXPECT_TRUE(tui.shows("one.pdf")) << tui.screen();
  EXPECT_FALSE(tui.shows("two.pdf")) << tui.screen();
}

TEST(TuiReceipts, NamesAreEscapedOnce) {
  Tui tui;
  ReceiptFacts run = run_of(1, {"bad\x1b[31m\nname\\x.pdf"});
  run.groups[0].rule_name = "R\tule";
  tui.loads(reports_of({run}));
  tui.press("2");

  EXPECT_TRUE(tui.shows(R"(bad\x1b[31m\nname\\x.pdf)")) << tui.screen();
  EXPECT_FALSE(tui.shows(R"(\\x1b)")) << tui.screen();
  EXPECT_TRUE(tui.shows(R"(Rule "R\tule")")) << tui.screen();
}

TEST(TuiRefresh, StartsAtOnceThenEveryThirtySecondsOneAtATime) {
  Tui tui;
  EXPECT_EQ(tui.wait(0s), Start::refresh);
  // Still at work, however long it takes: no second one, on a tick or on r.
  EXPECT_EQ(tui.wait(40s), Start::nothing);
  EXPECT_EQ(tui.press("r"), Start::nothing);

  tui.loads(reports_of({}));
  EXPECT_EQ(tui.press("r"), Start::refresh);
  tui.loads(reports_of({}));
  EXPECT_EQ(tui.wait(29s), Start::nothing);
  EXPECT_EQ(tui.wait(1s), Start::refresh);
}

TEST(TuiRefresh, AClockSetBackDoesNotStopTheRefresh) {
  Tui tui;
  tui.loads(reports_of({}));

  EXPECT_EQ(tui.wait(-3600s), Start::refresh);
}

TEST(TuiRefresh, TheScreenStaysUsableWhileOneIsAtWork) {
  Tui tui;
  tui.loads(reports_of({run_of(2, {"two.pdf"}), run_of(1, {"one.pdf"})}));
  ASSERT_EQ(tui.press("r"), Start::refresh);
  EXPECT_TRUE(tui.shows("refreshing")) << tui.screen();

  tui.press("2j");
  EXPECT_TRUE(tui.shows("one.pdf")) << tui.screen();
  EXPECT_EQ(tui.press("q"), Start::quit);
}

TEST(TuiRefresh, TheAgeOfTheDataIsShown) {
  Tui tui;
  tui.loads(reports_of({}));
  EXPECT_TRUE(tui.shows("refreshed 0 s ago")) << tui.screen();
  tui.wait(12s);
  EXPECT_TRUE(tui.shows("refreshed 12 s ago")) << tui.screen();
  tui.wait(170s);
  EXPECT_TRUE(tui.shows("refreshed 3 min ago")) << tui.screen();
}

TEST(TuiRefresh, BeforeTheFirstOneEndsTheScreenSaysItIsReading) {
  Tui tui;
  tui.wait(0s);

  EXPECT_TRUE(tui.shows("Reading")) << tui.screen();
  EXPECT_FALSE(tui.shows("not set up")) << tui.screen();
}

TEST(TuiRefresh, WhenItFailsTheLastGoodDataStaysWithAWarning) {
  Tui tui;
  tui.loads(reports_of({run_of(1, {"one.pdf"})}));
  tui.press("2");
  tui.wait(60s);
  tui.fails("database is\nmalformed");

  EXPECT_TRUE(tui.shows("one.pdf")) << tui.screen();
  const std::string warning = tui.line_with("! ");
  EXPECT_NE(warning.find("data from 1 min ago"), std::string::npos) << warning;
  EXPECT_NE(warning.find(R"(database is\nmalformed)"), std::string::npos) << warning;
  EXPECT_EQ(tui.colour_of("! data from"), foldaway::tui::stationery_dark().needs_you);

  tui.loads(reports_of({run_of(1, {"one.pdf"})}));
  EXPECT_FALSE(tui.shows("malformed")) << tui.screen();
  EXPECT_TRUE(tui.shows("refreshed 0 s ago")) << tui.screen();
}

TEST(TuiRefresh, WhenTheFirstOneFailsTheScreenSaysWhyAndNotThatNothingIsSetUp) {
  Tui tui;
  tui.fails("file is not a database");

  EXPECT_TRUE(tui.shows("file is not a database")) << tui.screen();
  EXPECT_FALSE(tui.shows("not set up")) << tui.screen();
}

TEST(TuiNoRecord, SaysToRunStart) {
  Tui tui;
  tui.loads(Reports{});

  EXPECT_TRUE(tui.shows("foldaway is not set up yet")) << tui.screen();
  EXPECT_TRUE(tui.shows("foldaway start")) << tui.screen();
}

TEST(TuiKeys, QuitWithQOrCtrlC) {
  Tui tui;
  EXPECT_EQ(tui.press("q"), Start::quit);
  EXPECT_EQ(tui.press(Event::CtrlC), Start::quit);
}

TEST(TuiKeys, TheBottomLineHoldsTheKeysThatWorkNow) {
  Tui tui;
  tui.loads(reports_of({run_of(1, {"a.pdf"})}));
  for (const char* key : {"Tab", "r refresh", "q quit"}) {
    EXPECT_NE(tui.lines().back().find(key), std::string::npos) << key << "\n" << tui.screen();
  }
  EXPECT_EQ(tui.lines().back().find("Esc"), std::string::npos) << tui.screen();

  tui.press("2l");
  EXPECT_NE(tui.lines().back().find("Esc"), std::string::npos) << tui.screen();
}

// Each colour is checked beside the word or mark that says the same thing.
TEST(TuiColours, EachHasOneMeaningSaidInWordsToo) {
  Tui tui;
  ReceiptFacts sort = run_of(5, {"a.pdf"});
  sort.left_alone.push_back({"not idle yet", 1, {"c.pdf"}});
  sort.needs_review.push_back(move_of(77, "e.pdf", MoveState::needs_review));
  ReceiptFacts undo = run_of(4, {"z.pdf"});
  undo.kind = RunKind::undo;
  undo.undid = 3;
  ReceiptFacts plain = run_of(3, {"y.pdf"});
  tui.loads(reports_of({sort, undo, plain}));
  tui.press("2");
  const foldaway::tui::Palette colours = foldaway::tui::stationery_dark();

  EXPECT_EQ(tui.colour_of("~/Downloads/a.pdf"), colours.moved);
  EXPECT_EQ(tui.colour_of("Left alone:"), colours.small_detail);
  EXPECT_EQ(tui.colour_of("Needs review:"), colours.needs_you);
  EXPECT_EQ(tui.colour_of("undid Run 3"), colours.put_back);
  EXPECT_EQ(tui.colour_of("●"), colours.moved);
  EXPECT_NE(tui.line_with("Run 5 ").find("1 needs review"), std::string::npos) << tui.screen();
}

TEST(TuiColours, ARunStillWorkingIsBlueAndSaysItIsNotFinished) {
  Tui tui;
  ReceiptFacts working = run_of(2, {"a.pdf"});
  working.state = RunState::running;
  tui.loads(reports_of({run_of(3, {"b.pdf"}), working}));
  tui.press("2");

  EXPECT_EQ(tui.colour_of("○ Run 2"), foldaway::tui::stationery_dark().coming_up);
  EXPECT_NE(tui.line_with("Run 2 ").find("not finished"), std::string::npos) << tui.screen();
}

TEST(TuiColours, WithNoneTheChosenRowIsStillMarked) {
  Tui tui;
  tui.loads(reports_of({run_of(12, {"new.pdf"}), run_of(11, {"old.pdf"})}));
  tui.press("2j");

  EXPECT_NE(tui.line_with("Run 11").find("▸"), std::string::npos) << tui.screen();
  EXPECT_EQ(tui.line_with("Run 12").find("▸"), std::string::npos) << tui.screen();
}

// ticket 44 adds the "make the window larger" message; until then a tiny window must only not crash.
TEST(TuiWindow, AnySizeIsDrawnAndQStillQuits) {
  Tui tui;
  tui.loads(reports_of({run_of(1, {"a.pdf"})}));
  for (const char* view : {"1", "2"}) {
    tui.press(view);
    for (const auto& [width, height] : {std::pair{80, 24}, {20, 6}, {3, 3}, {1, 1}}) {
      tui.width = width;
      tui.height = height;
      EXPECT_NO_THROW(tui.screen());
    }
  }
  EXPECT_EQ(tui.press("q"), Start::quit);
}

}  // namespace
