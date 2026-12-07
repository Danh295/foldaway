// The in-process test fixture for the Session and the command groups: a temp home folder (a harness::Sandbox, used
// in-process: its root is the home folder, with an empty Downloads folder and no data folder yet) and the test
// Filesystem and Clock to build a Session with. The Filesystem is the fault-injecting one with no faults set (the
// real disk); the Clock reads the real time but never waits.
#pragma once
#include <chrono>
#include <filesystem>

#include "clock.hpp"
#include "fault_filesystem.hpp"
#include "harness.hpp"

namespace session_fixture {

class QuickClock final : public foldaway::Clock {
 public:
  std::chrono::system_clock::time_point now() const override { return std::chrono::system_clock::now(); }
  void wait(std::chrono::seconds) const override {}
};

struct World {
  harness::Sandbox home;
  foldaway::FaultFilesystem filesystem{foldaway::FaultSettings{}};
  QuickClock clock;
};

}  // namespace session_fixture
