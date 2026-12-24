#pragma once
#include <ftxui/dom/elements.hpp>

#include "tui_state.hpp"

namespace foldaway::tui {

// The colours (spec-tui.md, Colours: the Stationery palette for a dark background), each with one meaning. A word,
// mark or position always says the same thing. Everything else is the terminal's own text colour.
struct Palette {
  ftxui::Color folder;        // foldaway itself: the outline, the selected row, the focused pane, keys
  ftxui::Color ink;           // the text on a selected row
  ftxui::Color moved;
  ftxui::Color coming_up;     // or a Run working
  ftxui::Color needs_you;     // needs review, and the warning that the data is old
  ftxui::Color put_back;
  ftxui::Color small_detail;  // left alone, and hints
  ftxui::Color border;        // unfocused panes
};

// Made when asked for, not once at start-up: FTXUI fits each colour to what the terminal can show as it is made.
Palette stationery_dark();

// The whole screen for this State in a window of this size.
ftxui::Element draw(const State& state, int width, int height, Time now);

}  // namespace foldaway::tui
