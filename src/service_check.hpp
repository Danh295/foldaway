#pragma once
#include <string>

namespace foldaway {

// The label `brew services` gives foldaway's launchd job, which runs `foldaway run --scheduled` every 30 minutes. The
// formula's service block pins it (`name macos:`), so it stays the same whichever Homebrew installed foldaway; change
// both together.
inline constexpr const char* kServiceLabel = "sh.brew.foldaway";

// The program asked; a test hook may name a stand-in instead (Hooks::launchctl in hooks.hpp).
inline constexpr const char* kLaunchctlProgram = "/bin/launchctl";

enum class ServiceState {
  loaded,      // launchd knows the job: the timer is set
  not_loaded,  // launchd says there is no such job
  unknown,     // launchctl could not be asked, or failed for another reason
};

// Asks launchd, best effort and read only, whether the background service is loaded, by running
// `launchctl print gui/<uid>/sh.brew.foldaway` (launchctl being the program named) and looking only at its exit
// status (0: loaded, 113: no such job). Never changes launchd. Waits a few seconds at most.
ServiceState service_state(const std::string& launchctl);

}  // namespace foldaway
