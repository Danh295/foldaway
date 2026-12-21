#pragma once
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "filesystem.hpp"
#include "journal.hpp"
#include "rule.hpp"

namespace foldaway {

class Database;  // the Record's private adapter (database.hpp); only the Session and the Mover hold one

// Whether a Move counts as moved: done, or done and since put back by an undo (undone). The one definition of it.
constexpr bool counts_as_moved(MoveState state) { return state == MoveState::done || state == MoveState::undone; }

// Whether a failed Move's stored reason is "move failed" (the system refused the rename), alone or followed by its
// words in brackets. Skip reasons are stored as their display words; this is the only match on that text.
bool is_move_failure(const std::string& reason);

// What a Run left alone, tallied one SkipCount per Skip reason in order of first appearance, each with at most
// SkipCount::kExamples examples: a file's name, then its detail in brackets when there is one.
class SkipTally {
 public:
  void add(const std::string& reason, const std::string& name, const std::string& detail);
  std::vector<SkipCount> take() { return std::move(counts_); }

 private:
  std::vector<SkipCount> counts_;
  std::map<std::string, std::size_t> index_;
};

// One Run's Receipt facts: what the Receipt printer renders.
struct ReceiptFacts {
  // Moves that count as moved, of one Rule into one folder: by the folder each came from (in the order those first
  // appear), then by file name in the order people read names (name_order_key in text.hpp).
  struct Group {
    std::string rule_name;
    std::filesystem::path folder;
    std::vector<MoveRecord> moves;
  };
  std::int64_t id = 0;
  RunKind kind = RunKind::sort;
  RunState state = RunState::running;
  Time started_at;
  std::optional<std::int64_t> undid;  // for an undo Run: the Run its Moves moved back
  // In the order each group's first Move was planned; looking::log then puts them in Rule order.
  std::vector<Group> groups;
  std::int64_t moved = 0;             // Moves that count as moved, those since put back included
  std::int64_t put_back = 0;          // of those, put back by an undo (still listed, so the history stays whole)
  std::int64_t unfinished = 0;        // planned, not yet recorded as moved
  // What it left alone: for a finished Run, what it saved as it finished; for an unfinished one, its refused Moves
  // so far.
  std::vector<SkipCount> left_alone;
  std::vector<MoveRecord> needs_review;  // needs-review Moves not yet resolved
  std::int64_t resolved = 0;             // needs-review Moves a person marked resolved (`review resolve`)
  // Whether `undo --run` may take it: not an undo Run, and some file is still where it put it.
  bool undoable = false;
};

// What `status` shows from the Record.
struct StatusFacts {
  struct LastRun {
    std::int64_t id = 0;
    RunKind kind = RunKind::sort;
    RunState state = RunState::running;
    Time started_at;
    std::int64_t moved = 0;   // Moves that count as moved, those an undo since put back included
    std::int64_t undone = 0;  // of those, put back by an undo
    std::vector<MoveRecord> failed_moves;  // its failed Moves worth showing: the system refused them (move failed)
  };
  // The most recent Run, in any state, with a Move that counts as moved or one the system refused.
  std::optional<LastRun> last_run;
  std::optional<LastError> last_error;
  std::vector<MoveRecord> needs_review;  // every needs-review Move not yet resolved, oldest first
  std::optional<Time> backlog_cutoff;
};

// What a file's story is looked up by: a path (current or earlier, absolute) or a bare name. Names compare as a Mac
// disk compares them (letter case and how an accent is written aside); a path also compares its folder above with
// links followed (so /var and /private/var agree), never looking at the file itself, which may be gone.
class FileLookup {
 public:
  static FileLookup by_name(const std::string& name);
  static FileLookup by_path(const std::filesystem::path& absolute);
  // What a person typed (`why`, `fix`): a path when it holds a "/" ("~/" is expanded, a relative path is taken from
  // the working directory), otherwise a bare name.
  static FileLookup typed(const std::string& text, const std::filesystem::path& home);
  // Whether it looks up a bare name (any folder), not one path.
  bool is_bare_name() const { return !path_key_; }
  // Whether a path is the one looked up (or has the name looked up).
  bool matches(const std::filesystem::path& path) const;

 private:
  FileLookup() = default;
  std::string folded_name_;
  std::optional<std::string> path_key_;  // for a path
};

// One Move in a file's story, with its Run.
struct StoryMove {
  std::int64_t run_id = 0;
  RunKind run_kind = RunKind::sort;
  Time run_started_at;
  MoveRecord move;
};
// A Learned rule just added, and the others for its extension it switched off (at most one is on per extension).
struct LearnedRuleAdded {
  std::int64_t id = 0;
  std::vector<LearnedRule> switched_off;
};
// A Learned rule as it is after switching it on or off, and the others for its extension that switching on turned off.
struct LearnedRuleSwitched {
  LearnedRule rule;
  std::vector<LearnedRule> switched_off;
};

// A file's story: the Moves of sort and fix Runs that carried one file, oldest first, joined where a fix Move starts
// from the destination of an earlier Move that counts as moved. An undo Run's Moves are told through the Move's
// put_back_by.
using FileStory = std::vector<StoryMove>;

// The Record is there but cannot be read (cannot be opened, is not a database, was made by a newer foldaway, or a
// read failed). what() is the detail, raw (the database's words), for the caller to word and escape. "No Record yet"
// is not this error: each report then holds what an empty Record holds. Thrown by the command groups that open an
// unlocked Session (Looking, Record edits), which fold SessionError from opening and DatabaseError from reads into it.
class RecordUnreadable : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// Everything foldaway has saved (GLOSSARY.md: Record), asked about in glossary words, with Move states, Run kinds and
// Run states as enumerations. A view: it does not own the database, which must outlive it. Reads throw DatabaseError.
//
// Ticket 25 covered status, `review resolve`'s lookup, the holds, the Learned rules, the Backlog cutoff and the Run
// undo takes; ticket 26 the Receipts; ticket 27 a file's story and "a file foldaway moved"; ticket 28 the small saves.
//
// The small saves never touch a file and throw DatabaseError. Each keeps its Lock rule, which the caller's Session
// gives: resolving a review and switching a Learned rule on or off are Record edits made without the Lock (an unlocked
// Session); keeping or clearing the Backlog cutoff, adding a Learned rule and saving the last error are made inside a
// locked Session. The unlocked Session hands out an UnlockedRecord (below), which has no locked saves.
class Record {
 public:
  // Not explicit: a Record is a view of an open Database, so code holding one can pass it where a Record is wanted.
  // Only the Session and the Mover hold one in src/ (tests/boundaries_test.cpp); tests hold one too.
  Record(Database& database) : database_(&database) {}  // NOLINT(google-explicit-constructor)

  // Every Run with a Move that is done, undone, or may have happened (planned or needs review), newest first, as its
  // Receipt facts. A Run none of whose Moves happened has no Receipt.
  std::vector<ReceiptFacts> receipts() const;

  // What `status` shows, read as today: the Run, failed Moves, last error and needs-review Moves in one go, then the
  // Backlog cutoff.
  StatusFacts status() const;

  // A Move by its id, as `review resolve` reads it, or nothing if there is none.
  std::optional<ReviewMove> move_for_review(std::int64_t move_id) const;

  // The original and destination paths of every needs-review Move not yet resolved: the holds a Run leaves alone.
  std::vector<ReviewHold> holds() const;

  // Every Learned rule, on or off, oldest first; only the enabled ones; the ones a fix Run added.
  std::vector<LearnedRule> learned_rules() const;
  std::vector<LearnedRule> enabled_learned_rules() const;
  std::vector<LearnedRule> learned_rules_added_by(std::int64_t run_id) const;

  // The Backlog cutoff, or nothing when every idle file is tidied.
  std::optional<Time> backlog_cutoff() const;

  // A Run's kind, or nothing if there is no such Run.
  std::optional<RunKind> run_kind(std::int64_t run_id) const;
  // The Run a bare `undo` reverses: the newest sort or fix Run with a done Move no earlier undo left unsettled.
  std::optional<std::int64_t> latest_undoable_run() const;

  // Every story with a Move from or to the file looked up, newest story first (the story whose first Move is newest).
  std::vector<FileStory> file_stories(const FileLookup& lookup) const;

  // Whether the file at path (with this state, as the Filesystem gives it) is one foldaway moved: the newest done Move
  // of a sort or fix Run that put this very file (same disk and inode) where it is now. The path must be that Move's
  // destination too, in the same folder under the same name (letter case aside), so a hard link elsewhere or under
  // another name is not taken for the file foldaway moved. Nothing if there is no such Move.
  std::optional<MoveOfFile> move_that_left_it_here(const Filesystem& filesystem, const std::filesystem::path& path,
                                                   const FileState& state) const;

  // Small saves (see above for each one's Lock rule).
  // Marks a needs-review Move resolved at this time: a person has looked. Throws if it does not need review or is
  // already resolved.
  void resolve_review(std::int64_t move_id, Time at);
  // Saves at as the Backlog cutoff unless one is already saved (that one is kept); forgets it (nothing to write when
  // there is none), so the Backlog is tidied like any other file.
  void keep_backlog_cutoff(Time at);
  void clear_backlog_cutoff();
  // Adds an enabled Learned rule made by the fix Run run_id, switching off any other for its extension.
  LearnedRuleAdded add_learned_rule(const std::string& extension, const std::filesystem::path& destination,
                                    std::int64_t run_id, Time at);
  // Switches a Learned rule on or off; nothing if there is no such rule.
  std::optional<LearnedRuleSwitched> switch_learned_rule(std::int64_t id, bool on);
  // Saves lines (plain text, one per problem) as the last error with its time, replacing any earlier one (ADR 0006);
  // with no lines, forgets the last error.
  void save_last_error(const std::vector<std::string>& lines, Time at);

 private:
  Database* database_;
};

// The Record as an unlocked Session gives it (session.hpp): every read and the two Record edits (resolving a review,
// switching a Learned rule on or off), but not the saves made inside a locked Session (the Backlog cutoff, adding a
// Learned rule, the last error), so code holding an unlocked Session cannot make them. reads() hands the plain
// read-only Record to code that takes one.
class UnlockedRecord : private Record {
 public:
  explicit UnlockedRecord(Database& database) : Record(database) {}

  const Record& reads() const { return *this; }

  using Record::backlog_cutoff;
  using Record::enabled_learned_rules;
  using Record::file_stories;
  using Record::holds;
  using Record::latest_undoable_run;
  using Record::learned_rules;
  using Record::learned_rules_added_by;
  using Record::move_for_review;
  using Record::move_that_left_it_here;
  using Record::receipts;
  using Record::run_kind;
  using Record::status;

  using Record::resolve_review;
  using Record::switch_learned_rule;
};

}  // namespace foldaway
