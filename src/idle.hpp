#pragma once
#include <chrono>
#include <cstdint>
#include <string>

#include "config.hpp"
#include "filesystem.hpp"
#include "rule.hpp"

namespace foldaway {

// A Rule's idle time in hours: the Rule's own idle_hours, else the rules file's top-level one (which is 24 when the
// file sets none). A Learned rule sets none of its own, so it gets the top-level value.
std::int64_t idle_hours_for(const Rule& rule, const RulesFile& rules);

enum class IdleState {
  idle,            // the file may move
  waiting,         // not idle yet
  date_in_future,  // its latest date is later than now, so its idle time cannot be told; it does not move
};

struct IdleVerdict {
  IdleState state = IdleState::idle;
  // waiting: the wait in plain words, such as "22 hours left, counted from when it was added".
  // date_in_future: which date, such as "when it was last changed".
  std::string detail;
};

// Whether a file is idle: the latest of its added, modified and (if known) last-opened dates is at least
// idle_hours before now. An idle time of 0 means idle at once, whatever the dates say. The words name last-opened
// only when macOS recorded an open more than a second later than the other two dates, so they never claim it was
// used when it was unknown.
IdleVerdict idle_verdict(const FileDates& dates, std::int64_t idle_hours, std::chrono::system_clock::time_point now);

// Whether a file is in the Backlog for a Backlog cutoff (ticket 13): added before the cutoff and already idle at it,
// by idle_verdict at the cutoff. Only dates at or before the cutoff count, as a later change or open says nothing
// about whether the file was idle then (and must not free an old file). A modified date after the cutoff is taken
// as the added date, the earliest the file can have been changed; a missing added date falls back to the modified
// date.
bool in_backlog(const FileDates& dates, std::int64_t idle_hours, std::chrono::system_clock::time_point cutoff);

}  // namespace foldaway
