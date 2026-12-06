#include "idle.hpp"

#include <algorithm>

#include "text.hpp"

namespace foldaway {
namespace {

// "1 hour", "2 hours".
std::string amount(std::int64_t n, const char* unit) {
  return count(n, unit, std::string(unit) + "s");
}

// Time left in plain words, always rounded up so the file is idle by the time stated: to the minute under a day
// ("5 hours 10 minutes", "1 minute"), to the hour from a day on ("3 days 2 hours").
std::string describe_left(std::chrono::system_clock::duration left) {
  using namespace std::chrono;
  const std::int64_t total_minutes = ceil<minutes>(left).count();
  if (total_minutes > 24 * 60) {
    const std::int64_t total_hours = ceil<hours>(left).count();
    const std::int64_t whole_days = total_hours / 24;
    const std::int64_t rest = total_hours % 24;
    return amount(whole_days, "day") + (rest > 0 ? " " + amount(rest, "hour") : "");
  }
  const std::int64_t whole_hours = total_minutes / 60;
  const std::int64_t mins = total_minutes % 60;
  if (whole_hours == 24) return amount(1, "day");
  if (whole_hours > 0) return amount(whole_hours, "hour") + (mins > 0 ? " " + amount(mins, "minute") : "");
  return amount(std::max<std::int64_t>(mins, 1), "minute");
}

// How far past now a date may be before it counts as in the future.
constexpr auto kFutureGrace = std::chrono::minutes(5);

}  // namespace

std::int64_t idle_hours_for(const Rule& rule, const RulesFile& rules) {
  return rule.idle_hours.value_or(rules.idle_hours);
}

IdleVerdict idle_verdict(const FileDates& dates, std::int64_t idle_hours, std::chrono::system_clock::time_point now) {
  if (idle_hours <= 0) return {};  // 0 means as soon as the file is settled, even if a date is in the future
  // Ties go to added, then modified, so last-opened is named only when it alone is the latest date. To be named it
  // must be more than a second later: it comes from Spotlight, whose dates are rounded differently from the disk's,
  // so the same moment can arrive a microsecond apart. The wait itself always runs from the very latest date.
  std::chrono::system_clock::time_point latest = dates.modified;
  const char* counted_from = "last changed";
  if (dates.added && *dates.added >= latest) {
    latest = *dates.added;
    counted_from = "added";
  }
  if (dates.last_opened && *dates.last_opened > latest) {
    if (*dates.last_opened > latest + std::chrono::seconds(1)) counted_from = "last opened";
    latest = *dates.last_opened;
  }
  // A date later than now cannot be explained (a bad archive, a wrong camera clock), so the file is flagged rather
  // than guessed about. A few minutes' grace covers a file written while the Plan is being made.
  if (latest > now + kFutureGrace) return {IdleState::date_in_future, std::string("when it was ") + counted_from};
  // Config only checks that idle_hours is not negative; capping it at about 1,000 years keeps the sum below from
  // overflowing while still meaning "never" for any real file.
  const std::int64_t capped = std::clamp<std::int64_t>(idle_hours, 0, 24 * 366 * 1000);
  const auto idle_from = latest + std::chrono::hours(capped);
  if (now >= idle_from) return {};
  return {IdleState::waiting, describe_left(idle_from - now) + " left, counted from when it was " + counted_from};
}

bool in_backlog(const FileDates& dates, std::int64_t idle_hours, std::chrono::system_clock::time_point cutoff) {
  const std::chrono::system_clock::time_point added = dates.added.value_or(dates.modified);
  if (added >= cutoff) return false;  // a new arrival
  FileDates then;
  then.added = added;
  then.modified = dates.modified <= cutoff ? dates.modified : added;
  if (dates.last_opened && *dates.last_opened <= cutoff) then.last_opened = dates.last_opened;
  return idle_verdict(then, idle_hours, cutoff).state == IdleState::idle;
}

}  // namespace foldaway
