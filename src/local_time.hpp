#pragma once
#include <chrono>
#include <string>

namespace foldaway {

// The local date and time to the minute, such as "2026-11-27 14:03", as the Receipt and `status` print it.
std::string local_time(std::chrono::system_clock::time_point at);

}  // namespace foldaway
