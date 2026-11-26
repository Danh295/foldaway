#pragma once
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

#include "config.hpp"
#include "filesystem.hpp"
#include "rule.hpp"

namespace foldaway {

// A Rule's idle time in hours: the Rule's own idle_hours, else the rules file's top-level one (which is 24 when the
// file sets none). A Learned rule sets none of its own, so it gets the top-level value.
std::int64_t idle_hours_for(const Rule& rule, const RulesFile& rules);

// Whether a file is idle: the latest of its added, modified and (if known) last-opened dates is at least
// idle_hours before now. Empty when it is idle; otherwise plain words for the wait, such as
// "22 hours left, counted from when it was added". The words name last-opened only when macOS recorded an open
// strictly later than the other two dates, so they never claim it was used when it was unknown.
std::optional<std::string> idle_wait(const FileDates& dates, std::int64_t idle_hours,
                                     std::chrono::system_clock::time_point now);

}  // namespace foldaway
