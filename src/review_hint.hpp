#pragma once
#include <cstdint>
#include <string>

namespace foldaway {

// The words that tell a person how to close a Move that needs review (`review resolve`, record_edits.hpp), printed
// wherever such a Move is listed.
std::string review_resolve_hint(std::int64_t move_id);

}  // namespace foldaway
