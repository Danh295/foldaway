#pragma once
#include <filesystem>
#include <ostream>
#include <string>
#include <vector>

#include "journal.hpp"
#include "record.hpp"

namespace foldaway {

// The Receipt (GLOSSARY.md): what a Run moved and where, grouped by Rule and destination folder, what it left alone
// and why, and the exact command that undoes it. Printed from the Record's Receipt facts alone, so `log` shows the
// same Receipt at any later time.

// How many file names a group shows before "+N more" (without --full).
inline constexpr std::size_t kReceiptNamesShown = 5;

// One line of a Receipt: its text, already escaped, and what it is about, which a screen may show as a colour (the
// words say it too).
struct ReceiptLine {
  enum class Kind { plain, moved, put_back, left_alone, needs_review };
  Kind kind = Kind::plain;
  std::string text;
};

// One Run's Receipt as lines, the same words in the same order for `log` and the TUI. full is as for print_receipt.
std::vector<ReceiptLine> receipt_lines(const ReceiptFacts& run, const std::filesystem::path& home, bool full);

// Prints one Run's Receipt from its facts in the Record; it decides nothing. full lists every moved file with both
// paths instead of a few names per group.
void print_receipt(const ReceiptFacts& run, const std::filesystem::path& home, bool full, std::ostream& out);

}  // namespace foldaway
