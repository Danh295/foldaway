#pragma once
#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <string>

namespace foldaway {

// `review resolve <id>` (ticket 11): marks a needs-review Move resolved, once a person has looked. Changes only the
// record, never a file, so it needs neither the Lock nor recovery. Says whether resolving makes a Move undoable
// again: a resolved reverse Move (an undo's) leaves the Move it was putting back undoable, since undo checks the
// file's identity before it moves anything; a resolved Move of a sort Run was never recorded as moved, so it is not
// undoable. Either way a Run no longer leaves alone a file at its paths. Returns the exit status: 0 when the Move is
// now resolved (or already was), 1 when there is no such Move or it does not need review.
int review_resolve_command(const std::filesystem::path& home, std::int64_t move_id, std::ostream& out,
                           std::ostream& err);

// The words that tell a person how to close a Move that needs review, printed wherever such a Move is listed.
std::string review_resolve_hint(std::int64_t move_id);

}  // namespace foldaway
