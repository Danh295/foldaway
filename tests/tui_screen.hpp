// The TUI's tests: keys and reports in, screen text out (spec-tui.md, Testing Decisions). How to write one:
//
// - Do what a user does and check what they would see. Make a Tui, give it reports with loads() (made by hand here, or
//   by the real commands on a temp home folder, as in tui_refresh_test.cpp), press keys, let time pass, then read
//   screen(). Never check a State's fields or how a screen is built.
// - Also check what the TUI asked the shell to start: press() and wait() return it. Nothing is ever really started
//   here: a test answers a refresh itself, with loads() or fails().
// - Time stands still until wait() moves it. The window is 100 by 30 unless the test sets width and height.
// - Colour is checked only where it carries a meaning, with colour_of(), beside the word or mark that says the same.
// - The shell (src/tui.cpp: the loop, the background work) has no test. Check it by hand in a throwaway home folder,
//   and list what was checked in the ticket.
#pragma once
#include <chrono>
#include <filesystem>
#include <ftxui/component/event.hpp>
#include <ftxui/dom/node.hpp>
#include <ftxui/screen/screen.hpp>
#include <ftxui/screen/string.hpp>
#include <ftxui/screen/terminal.hpp>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "tui_screens.hpp"
#include "tui_state.hpp"

namespace tui_screen {

struct Tui {
  // Colours are as in a terminal that can show them all, whatever terminal runs the tests.
  explicit Tui(const std::filesystem::path& home = "/Users/me") : state(home) {
    ftxui::Terminal::SetColorSupport(ftxui::Terminal::Color::TrueColor);
  }

  foldaway::tui::State state;
  foldaway::Time now{std::chrono::seconds{1'800'000'000}};
  int width = 100;
  int height = 30;

  foldaway::tui::Start press(const ftxui::Event& key) { return state.key(key, now); }
  // Each letter or digit is one key.
  foldaway::tui::Start press(const std::string& keys) {
    foldaway::tui::Start last = foldaway::tui::Start::nothing;
    for (const char key : keys) last = press(ftxui::Event::Character(key));
    return last;
  }
  // Lets this long pass, then ticks once.
  foldaway::tui::Start wait(std::chrono::seconds how_long) {
    now += how_long;
    return state.tick(now);
  }
  // Asks for a refresh, as at the start or on r, unless one is already at work; it ends with these reports, or fails.
  void loads(foldaway::tui::Reports reports) { ends({std::move(reports), ""}); }
  void fails(const std::string& why) { ends({std::nullopt, why}); }

  std::vector<std::string> lines() const {
    const ftxui::Screen screen = drawn();
    std::vector<std::string> lines;
    for (int y = 0; y < height; ++y) {
      std::string line;
      for (int x = 0; x < width; ++x) {
        const std::string& character = screen.CellAt(x, y).character;
        // A cell nothing was drawn on is empty, and so is the second half of a wide character.
        const bool half = x > 0 && ftxui::string_width(screen.CellAt(x - 1, y).character) == 2;
        line += character.empty() && !half ? " " : character;
      }
      line.erase(line.find_last_not_of(' ') + 1);
      lines.push_back(line);
    }
    return lines;
  }
  std::string screen() const {
    std::string all;
    for (const std::string& line : lines()) all += line + "\n";
    return all;
  }
  bool shows(const std::string& text) const { return screen().find(text) != std::string::npos; }
  // The first line holding text; fails the test when there is none.
  std::string line_with(const std::string& text) const {
    for (const std::string& line : lines()) {
      if (line.find(text) != std::string::npos) return line;
    }
    throw std::runtime_error("no line holds \"" + text + "\" in:\n" + screen());
  }
  // The colour of the first character of text, where it first shows.
  ftxui::Color colour_of(const std::string& text) const {
    const ftxui::Screen screen = drawn();
    for (int y = 0; y < height; ++y) {
      for (int x = 0; x < width; ++x) {
        std::string rest;
        for (int i = x; i < width && rest.size() < text.size(); ++i) rest += screen.CellAt(i, y).character;
        if (rest.starts_with(text)) return screen.CellAt(x, y).foreground_color;
      }
    }
    throw std::runtime_error("\"" + text + "\" is not on the screen:\n" + this->screen());
  }

 private:
  void ends(foldaway::tui::RefreshResult result) {
    if (!state.refreshing()) press("r");
    state.refreshed(std::move(result));
  }
  ftxui::Screen drawn() const {
    ftxui::Screen screen(width, height);
    ftxui::Render(screen, foldaway::tui::draw(state, width, height, now));
    return screen;
  }
};

}  // namespace tui_screen
