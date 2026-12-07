#pragma once
#include <filesystem>
#include <iosfwd>

#include "tidying.hpp"

namespace foldaway {

// The CLI adapter's text for the Tidying reports (tidying.hpp): each prints its report exactly as the command printed
// it before reports, and decides nothing. Text a user or the disk controls is escaped here, once. The exit status is
// the CLI's (cli.cpp).

// `run`: on out, Recovery's outcome, then every item under its Source folder, the summary line and where the Receipt
// is; on err, the problems and notices, how the Run stopped, a last error that could not be saved, the Source folders
// not read and a record that could not be finished, in that order.
void print_run(const RunReport& report, const std::filesystem::path& home, std::ostream& out, std::ostream& err);

// `run --backlog`: the same, without Recovery's outcome, which the CLI shows before the Backlog question.
void print_run_after_question(const RunReport& report, const std::filesystem::path& home, std::ostream& out,
                              std::ostream& err);

// `undo`: on out, Recovery's outcome, then what became of each file, the summary line, the undo Run's number and the
// Learned rules that stay; on err, why it took no Run, the Learned rules that could not be read and a record that could
// not be finished.
void print_undo(const UndoReport& report, const std::filesystem::path& home, std::ostream& out, std::ostream& err);

}  // namespace foldaway
