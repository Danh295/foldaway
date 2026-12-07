#pragma once
#include <filesystem>
#include <iosfwd>

#include "database.hpp"
#include "planner.hpp"
#include "record.hpp"

namespace foldaway {

// The parts of `start` (first-time setup) and `run --backlog` (ticket 13) that do not need the command line: the
// dry-run summary, the Backlog question and what is saved for each answer, and the closing advice about the timer.
// Cli takes the Lock, reads the rules file and makes the Plan.

// A short dry run: per Source folder, how many files would move to each destination folder (by Rule), and how many
// items would be left alone for each reason. Says nothing has moved.
void print_plan_summary(const Plan& plan, const std::filesystem::path& home, std::ostream& out);

// The Backlog question at setup. Yes clears any cutoff, so the next Run tidies the files already there. No keeps the
// cutoff already saved, or saves planned_at (when the summary's Plan was made, so the files left alone are the ones
// shown) as the cutoff. Throws DatabaseError if the answer cannot be saved.
void ask_backlog_at_start(Record record, Database::Time planned_at, std::istream& in, std::ostream& out);

// `run --backlog`: asks the Backlog question again, before the Run plans. Yes clears the cutoff, so this Run tidies
// the Backlog; No keeps it. With no cutoff saved there is nothing to ask, and it says so. Throws DatabaseError if the
// record cannot be read or written.
void ask_backlog_again(Record record, std::istream& in, std::ostream& out);

// How to start the timer (foldaway never edits launchd itself) and the one-time Downloads permission prompt.
void print_timer_advice(std::ostream& out);

}  // namespace foldaway
