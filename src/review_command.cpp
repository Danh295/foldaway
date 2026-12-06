#include "review_command.hpp"

#include <optional>
#include <ostream>

#include "clock.hpp"
#include "database.hpp"
#include "paths.hpp"
#include "printable.hpp"
#include "record.hpp"
#include "session.hpp"

namespace foldaway {

std::string review_resolve_hint(std::int64_t move_id) {
  return "once you have looked: foldaway review resolve " + std::to_string(move_id);
}

int review_resolve_command(const std::filesystem::path& home, std::int64_t move_id, std::ostream& out,
                           std::ostream& err) {
  const auto no_such_move = [&] {
    err << "There is no Move " << move_id << ". \"foldaway log\" lists the Moves that need review.\n";
    return 1;
  };
  try {
    // Never makes a database (or its folder) that is not there: with none, there is no Move.
    const std::optional<UnlockedSession> session = UnlockedSession::open(home);
    if (!session) return no_such_move();
    const std::optional<ReviewMove> move = session->record().move_for_review(move_id);
    if (!move) return no_such_move();
    if (move->state != MoveState::needs_review) {
      err << "Move " << move_id << " does not need review (it is " << word(move->state);
      if (move->state == MoveState::planned) {
        err << ": its Run stopped part way and has not been settled yet; the next \"foldaway run\" or \"foldaway "
               "undo\" settles it";
      }
      err << ").\n";
      return 1;
    }
    if (move->resolved) {
      out << "Move " << move_id << " is already resolved.\n";
      return 0;
    }
    session->database().resolve_review(move_id, SystemClock().now());
    out << "Move " << move_id << " (" << printable(move->original.filename().string())
        << ") is marked resolved. No file was touched.\n";
    if (move->reversed_run) {
      // An undo's Move: the Move it was putting back is settled again. Undo compares the file's identity before it
      // moves anything, so offering it again cannot replace or lose a file.
      if (move->reversed_state == MoveState::done) {
        out << "The move it was putting back (Run " << *move->reversed_run << ") is undoable again: \"foldaway "
            << "undo --run " << *move->reversed_run << "\" puts the file back if it is still at "
            << display_path(move->original, home) << ", unchanged. If the file is already back, the record still "
            << "lists it as moved by Run " << *move->reversed_run << ", and undo says it is no longer where it was "
            << "moved.\n";
      } else {
        out << "The move it was putting back (Run " << *move->reversed_run << ") is " << word(*move->reversed_state)
            << ", so undo is not changed by this.\n";
      }
    } else {
      out << "It is not undoable: the move was never recorded as done, so undo leaves it alone. Runs no longer "
          << "leave alone a file at " << display_path(move->original, home) << " or "
          << display_path(move->destination, home) << " because of it.\n";
    }
  } catch (const SessionError& e) {
    err << "foldaway: " << printable(e.what()) << "\n";
    return 1;
  } catch (const DatabaseError& e) {
    err << "foldaway: " << printable(e.what()) << "\n";
    return 1;
  }
  return 0;
}

}  // namespace foldaway
