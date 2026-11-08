#include "rule_engine.hpp"

namespace stowaway {

const Rule* first_matching_rule(const FileDetails&, std::span<const Rule>, std::chrono::system_clock::time_point) {
  // TODO(Danny): write the matcher. Your first test should fail against this, then pass once you fill it in.
  return nullptr;
}

}  // namespace stowaway
