#pragma once
#include <chrono>

namespace foldaway {

// The time, as a seam: the Planner reads the clock only through this, so tests can fix it.
class Clock {
 public:
  virtual ~Clock() = default;
  virtual std::chrono::system_clock::time_point now() const = 0;
};

class SystemClock final : public Clock {
 public:
  std::chrono::system_clock::time_point now() const override { return std::chrono::system_clock::now(); }
};

}  // namespace foldaway
