#pragma once
#include <filesystem>
#include <ostream>
#include <vector>

#include "journal.hpp"
#include "mover.hpp"
#include "planner.hpp"

namespace foldaway {

// The Receipt (GLOSSARY.md): what a Run moved and where, grouped by Rule and destination folder, what it left alone
// and why, and the exact command that undoes it. Built from the Journal alone, so `log` shows the same Receipt at any
// later time.

// How many file names a group shows before "+N more" (without --full).
inline constexpr std::size_t kReceiptNamesShown = 5;

// What a Run left alone, one SkipCount per Skip reason in order of first appearance: the items the Plan left alone
// and the Moves the Mover's last check refused. Saved with the Run, since a rescan cannot recover it.
std::vector<SkipCount> skip_counts(const Plan& plan, const RunOutcome& outcome);

// Prints one Run's Receipt. full lists every moved file with both paths instead of a few names per group.
void print_receipt(const RunRecord& run, const std::filesystem::path& home, bool full, std::ostream& out);

}  // namespace foldaway
