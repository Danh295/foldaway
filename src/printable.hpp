#pragma once
#include <string>
#include <string_view>

namespace foldaway {

// The one way foldaway makes text from outside (file names, paths, Rule names, the system's and the database's
// error words) safe to print. Control characters (bytes 0-31 and 127) are written as escapes ("\n", "\r", "\t", or
// "\x07"), so a file name such as Finder's "Icon\r", or one holding a line break or a terminal colour code, cannot
// break a line of output or change the terminal. A backslash is written as two, so a name holding the text "a\nb"
// is shown differently from one holding a real line break. The C1 controls, the bidirectional controls and marks, and
// the line and paragraph separators, which take more than one byte, are written as "\u{202e}" so they cannot steer
// the terminal, break a line or reorder how a name reads.
// Everything else, accents included, is kept as it is. Apply it once, where the text is printed: what is stored keeps
// the real text.
std::string printable(std::string_view text);

}  // namespace foldaway
