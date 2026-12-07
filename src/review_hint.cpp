#include "review_hint.hpp"

namespace foldaway {

std::string review_resolve_hint(std::int64_t move_id) {
  return "once you have looked: foldaway review resolve " + std::to_string(move_id);
}

}  // namespace foldaway
