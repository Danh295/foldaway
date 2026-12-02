#pragma once

namespace foldaway {

// The label `brew services` gives foldaway's launchd job (the formula's service block), which runs
// `foldaway run --scheduled` every 30 minutes.
inline constexpr const char* kServiceLabel = "homebrew.mxcl.foldaway";

enum class ServiceState {
  loaded,      // launchd knows the job: the timer is set
  not_loaded,  // launchd says there is no such job
  unknown,     // launchctl could not be asked, or failed for another reason
};

// Asks launchd, best effort and read only, whether the background service is loaded, by running
// `launchctl print gui/<uid>/homebrew.mxcl.foldaway` and looking only at its exit status (0: loaded, 113: no such
// job). Never changes launchd. Waits a few seconds at most.
ServiceState service_state();

}  // namespace foldaway
