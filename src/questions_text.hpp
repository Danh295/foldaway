#pragma once
#include <filesystem>
#include <iosfwd>

#include "database.hpp"
#include "planner.hpp"

namespace foldaway {

// The CLI adapter's text around the Backlog question of `start` and `run --backlog` (tidying.hpp: the look and the
// answer): the dry-run summary, what is said before the question and after each answer, and the closing advice about
// the timer. The CLI asks the question itself (prompt.hpp), between the look and the answer.

// The question both commands ask, for ask_yes_no.
inline constexpr const char* kBacklogQuestion = "Tidy the Backlog?";

// A short dry run: per Source folder, how many files would move to each destination folder (by Rule), and how many
// items would be left alone for each reason. Says nothing has moved.
void print_plan_summary(const Plan& plan, const std::filesystem::path& home, std::ostream& out);

// `start`: what the Backlog is, before the question.
void print_backlog_intro_at_start(std::ostream& out);
// `start`: what the answer means. Yes: the next Run tidies the Backlog; No: it is left alone for good.
void print_backlog_answer_at_start(bool tidy, std::ostream& out);

// `run --backlog` with no cutoff saved: there is nothing to ask.
void print_no_backlog(std::ostream& out);
// `run --backlog`: the Backlog left alone since cutoff, before the question.
void print_backlog_intro_again(Database::Time cutoff, std::ostream& out);
// `run --backlog`: what the answer means. Yes: this Run tidies the Backlog; No: it is still left alone.
void print_backlog_answer_again(bool tidy, std::ostream& out);

// How to start the timer (foldaway never edits launchd itself) and the one-time Downloads permission prompt.
void print_timer_advice(std::ostream& out);

}  // namespace foldaway
