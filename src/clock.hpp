#pragma once
#include <chrono>
#include <thread>

namespace foldaway {

// The time, as a seam: the Planner reads the clock and waits only through this, so tests can fix the time and
// wait without taking real time.
class Clock {
 public:
  virtual ~Clock() = default;
  virtual std::chrono::system_clock::time_point now() const = 0;
  // Pauses for this long (the readiness check's gap between two looks at a file).
  virtual void wait(std::chrono::seconds how_long) const = 0;
};

class SystemClock final : public Clock {
 public:
  std::chrono::system_clock::time_point now() const override { return std::chrono::system_clock::now(); }
  void wait(std::chrono::seconds how_long) const override { std::this_thread::sleep_for(how_long); }
};

}  // namespace foldaway
