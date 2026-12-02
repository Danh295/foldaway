#pragma once
#include <string>
#include <string_view>

namespace foldaway {

// A name or path made safe to print: control characters (bytes 0-31 and 127) are written as escapes ("\n", "\r",
// "\t", or "\x07"), so a file name such as Finder's "Icon\r", or one holding a line break or a terminal colour code,
// cannot break a line of output or change the terminal. The C1 controls, the bidirectional controls and marks, and
// the line and paragraph separators, which take more than one byte, are written as "\u{202e}" so they cannot steer
// the terminal, break a line or reorder how a name reads.
// Everything else, accents included, is kept as it is.
std::string printable(std::string_view text);

}  // namespace foldaway
