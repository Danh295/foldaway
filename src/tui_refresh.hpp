#pragma once
#include <filesystem>
#include <optional>
#include <string>

#include "looking.hpp"

namespace foldaway::tui {

// What one refresh collects, for every tab.
struct Reports {
  StatusReport status;
  LogReport log;
};

// How a refresh ended: every report, or none and why (raw words, for the screen to escape). Never part of them, so
// what is on screen always comes from one refresh.
struct RefreshResult {
  std::optional<Reports> reports;
  std::string error;
};

// Runs the looks, each with its own unlocked Session. Runs off the screen's thread, so it never throws and touches
// nothing but its arguments. launchctl is the program asked about the timer (service_check.hpp).
RefreshResult refresh(const std::filesystem::path& home, const std::string& launchctl);

}  // namespace foldaway::tui
