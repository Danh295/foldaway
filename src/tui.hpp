#pragma once
#include <filesystem>

#include "hooks.hpp"

namespace foldaway::tui {

// The TUI (.scratch/foldaway/spec-tui.md): a second adapter over the command groups, in three parts, with the looks a
// refresh runs beside them (tui_refresh.hpp).
//  - State (tui_state.hpp) takes keys, ticks and results, and says what to start next.
//  - Screens (tui_screens.hpp) draw a State at a window size: pure functions.
//  - The shell (here) is the loop, the terminal and the background work. No test reaches it, so it decides nothing.

// Opens the TUI for this home folder and returns the exit status once the user quits. Standard input and output must
// both be terminals.
int run(const std::filesystem::path& home, const Hooks& hooks);

}  // namespace foldaway::tui
