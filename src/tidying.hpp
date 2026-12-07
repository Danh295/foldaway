#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "clock.hpp"
#include "filesystem.hpp"
#include "hooks.hpp"
#include "mover.hpp"
#include "planner.hpp"
#include "record.hpp"
#include "rules.hpp"
#include "session.hpp"

namespace foldaway {

// Tidying (spec-core-reshape.md, Command groups): the commands that change files. Each works inside a locked Session
// (the Lock held, Recovery run first) and returns a report value; it never prints, reads the terminal or decides an
// exit status. The pattern is the one written at the top of looking.hpp, with one difference: a Run gathers facts on
// the way (the data folder left out, Recovery's outcome) before it can fail, so every way a Run ends is a kind of
// report carrying what was gathered, not a thrown error.

// What became of one item of a Run's Plan.
struct RunItem {
  enum class Result {
    moved,         // the file moved to destination
    needs_review,  // the rename gave an unexpected error: the file may now be at destination
    left_alone,    // by the Plan, or by the re-check just before the move: skip says why
    not_tried,     // the Plan meant to move it, but the Run stopped first (the record could not be saved)
  };
  Result result = Result::left_alone;
  std::filesystem::path source_folder;  // as named in the rules file
  std::filesystem::path source;         // the item's full path in its Source folder
  std::string rule_name;                // the Rule that matched; empty when none did
  std::filesystem::path destination;    // moved: where it went; needs_review: where it may be
  std::optional<SkipReason> skip;       // left_alone: why
  std::string detail;                   // more about the skip or the needs-review; may be empty
  std::int64_t move_id = 0;             // needs_review: the Move to resolve
};

// `run`: what a Run did, or why it stopped before carrying out a Plan.
struct RunReport {
  // How the Run ended. Only carried_out moved files; every other kind moved nothing.
  enum class Ended {
    carried_out,         // the Plan was carried out (it may still have moved nothing); see items
    before_setup,        // a timer Run with no rules file and no data folder: nothing was made
    lock_held,           // a timer Run found another command holding the Lock, and gave up quietly
    rules_unusable,      // rules_problems; a timer Run saved them as the last error (see last_error_not_saved)
    session_failed,      // session_error: taking the Lock, opening the Record or saving Recovery failed
    record_unreadable,   // the Record could not be read for the Plan (database_error); saved as the last error
    intent_not_saved,    // the intent record could not be saved (database_error), before any file was touched
    question_failed,     // the Backlog question's read or save failed (database_error); see OpenRun
  };
  Ended ended = Ended::carried_out;
  bool scheduled = false;  // the timer's Run (`--scheduled`)

  // Raw lines, not escaped, in today's order: the problems with the rules file, then the count line.
  std::vector<std::string> rules_problems;
  std::vector<RulesNotice> notices;  // a Source folder left out because it is foldaway's own data folder
  std::optional<SessionError> session_error;
  RecoveryOutcome recovery;    // what Recovery settled before planning
  std::string database_error;  // the database's words, raw, for record_unreadable, intent_not_saved, question_failed

  std::vector<RunItem> items;                   // every item of the Plan, in Plan order
  std::vector<SourceProblem> source_problems;   // the Source folders that could not be read
  std::optional<std::int64_t> run_id;           // the Run's number; empty when nothing moved (no Run is saved)
  // Set when the record could not be written mid-Run: the files listed as moved did move, the rest were not
  // touched, and the Run is left for Recovery.
  std::string record_error;
  // The database's words when the last error could not be saved (nothing when it was saved, or nothing was to be).
  std::optional<std::string> last_error_not_saved;

  std::size_t moved() const;
  std::size_t needing_review() const;
};

namespace tidying {

// A Run opened up to just before planning: the Lock held, the rules read, the data folder left out, Recovery done.
// Interim until ticket 35 turns `run --backlog`'s question into a look and an answer: the CLI asks between
// begin_run and finish, through record().
class OpenRun {
 public:
  // What the Run has gathered so far (notices, Recovery's outcome).
  const RunReport& report() const { return report_; }
  // The Record, for the Backlog question (until ticket 35).
  Record record() const { return session_->record(); }

  // Plans (Planner::for_run), carries out the Plan, saves or clears the last error, and lets the Lock go.
  RunReport finish() &&;
  // The Backlog question failed with the database's words: nothing is planned or moved; lets the Lock go.
  RunReport question_failed(const std::string& words) &&;

 private:
  friend std::variant<OpenRun, RunReport> begin_run(const std::filesystem::path&, bool, Filesystem&, const Clock&,
                                                    const Hooks&);
  OpenRun(LockedSession session, Rules rules, const Hooks& hooks, RunReport report)
      : session_(std::move(session)), rules_(std::move(rules)), hooks_(hooks), report_(std::move(report)) {}
  // Saves lines as the last error (none: forgets it). Notes a failure in the report and returns false.
  bool save_last_error(const std::vector<std::string>& lines);

  std::optional<LockedSession> session_;
  Rules rules_;
  Hooks hooks_;
  RunReport report_;
};

// The first part of `run`, in today's order. A manual Run reads the rules file first, so a missing or broken one makes
// nothing on disk. A timer Run (scheduled) before setup (no rules file and no data folder) makes nothing at all; then
// it takes the Lock before reading the rules file (giving up quietly if it is held) and saves a rules file it cannot
// use as the last error. Then the Record is opened, the data folder left out of the Source folders, and Recovery run.
// Returns the open Run, or the report of a Run that ended before planning. filesystem and clock must outlive the
// OpenRun.
std::variant<OpenRun, RunReport> begin_run(const std::filesystem::path& home, bool scheduled, Filesystem& filesystem,
                                           const Clock& clock, const Hooks& hooks);

// `run`: begin_run then finish. The Lock is let go before it returns.
RunReport run(const std::filesystem::path& home, bool scheduled, Filesystem& filesystem, const Clock& clock,
              const Hooks& hooks);

}  // namespace tidying

// `undo`: what an undo put back and what it left, or why it took no Run. Every ending is a kind, as for a Run: Recovery
// runs first, and its outcome must still be shown when the undo then stops.
struct UndoReport {
  enum class Ended {
    tried,            // it tried to put back what it could of Run undoing: see moves and unsettled
    no_such_run,      // Run asked does not exist; or, with none asked, no Run has files left (or there is no Record)
    is_an_undo,       // Run asked is itself an undo, and undoing an undo is not supported
    nothing_left,     // every file Run undoing moved is already back
    session_failed,   // session_error: taking the Lock, opening the Record or saving Recovery failed
    not_started,      // reading the Record or saving the intent record failed (database_error); nothing was moved
  };
  Ended ended = Ended::tried;
  std::optional<std::int64_t> asked;  // the Run asked for (`--run N`), if any

  std::optional<SessionError> session_error;
  RecoveryOutcome recovery;    // what Recovery settled first
  std::string database_error;  // the database's words, raw, for not_started

  std::int64_t undoing = 0;               // the Run being undone (tried, nothing_left)
  std::optional<std::int64_t> run_id;     // the undo Run; empty when nothing moved back and nothing needs review
  std::vector<UndoMoveOutcome> moves;     // one per Move it tried, in the order they were planned
  std::vector<UnsettledMove> unsettled;   // Moves of Run undoing whose outcome is unknown: never touched
  // Set when the record could not be written part way: the files listed as put back did move, the rest were not
  // touched.
  std::string record_error;
  // The enabled Learned rules Run undoing added: undo never changes rules, so they stay (tried only).
  std::vector<LearnedRule> learned_rules_kept;
  // The database's words, raw, when those Learned rules could not be read.
  std::optional<std::string> learned_rules_unreadable;

  std::size_t moved_back() const;
  // How many files were left where they are: not put back, needing review, or with an unknown outcome.
  std::size_t left() const;
};

namespace tidying {

// `undo [--run N]`: puts back the files of Run N, or of the latest sort or fix Run that still has files to put back
// (never an undo Run). With no Record there is no Run to undo, and nothing is made, not even the data folder. Takes
// the Lock (refusing if it is held), runs Recovery first, and lets the Lock go before it returns.
UndoReport undo(const std::filesystem::path& home, std::optional<std::int64_t> run, Filesystem& filesystem,
                const Clock& clock);

}  // namespace tidying
}  // namespace foldaway
