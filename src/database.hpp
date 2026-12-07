#pragma once
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "journal.hpp"
#include "rule.hpp"

struct sqlite3;

namespace foldaway {

// Anything the database refused, with a message fit to print.
class DatabaseError : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// The only module that talks to SQLite. It owns the schema and its ordered migrations (the schema version is the
// database's user-version), and writes the Journal's Runs and Moves. Every write is its own transaction with a
// full sync, so what a call has returned from is on disk. One Database per open file; not copyable.
class Database {
 public:
  // Opens the database at path, creating it if missing (its folder must exist), and brings its schema up to date.
  // Throws DatabaseError if it cannot be opened or was made by a newer foldaway.
  explicit Database(const std::filesystem::path& path);
  // Opens the database at path only if it is already there, for commands that only read: never creates the file
  // or its folder. Returns nothing if there is no database yet; otherwise as the constructor, which brings an older
  // schema up to date.
  static std::unique_ptr<Database> open_existing(const std::filesystem::path& path);
  ~Database();
  Database(const Database&) = delete;
  Database& operator=(const Database&) = delete;

  // The schema version this program writes.
  static int schema_version();

  using Time = std::chrono::system_clock::time_point;

  // Starts a Run and saves all its Moves as planned, in one transaction: the intent record. Returns the Run's id
  // and fills move_ids with each Move's id, in the same order as moves.
  std::int64_t start_run(RunKind kind, Time at, const std::vector<PlannedMove>& moves,
                         std::vector<std::int64_t>& move_ids);
  // Records the path a Move is about to try, before the rename that tries it, so the record always names every
  // place the file may now be.
  void set_destination(std::int64_t move_id, const std::filesystem::path& destination);
  void mark_done(std::int64_t move_id, Time at);
  // A Move that did not happen, with the reason in words.
  void mark_failed(std::int64_t move_id, const std::string& reason, Time at);
  // A Move whose outcome cannot be told (the rename gave an unexpected error, so the file may have moved): nothing
  // more is done with it until a person looks.
  void mark_needs_review(std::int64_t move_id, const std::string& reason, Time at);
  // An undo Run's Move is done: in one transaction it is marked done and the Move it reverses marked undone, so the
  // two never disagree. Throws if either is not in the state expected (planned, and done).
  void mark_reversed(std::int64_t reverse_move_id, std::int64_t original_move_id, Time at);
  // A Run's kind, or nothing if there is no such Run.
  std::optional<RunKind> run_kind(std::int64_t run_id);
  // The newest sort or fix Run, in any state, that still has a done Move no earlier undo left unsettled: what a
  // bare `undo` reverses.
  std::optional<std::int64_t> latest_undoable_run();
  // A Run's done Moves to move back, and the Moves whose outcome is unknown.
  UndoableMoves undoable_moves(std::int64_t run_id);
  // Marks a Run finished and saves, in the same transaction, what it left alone (one SkipCount per reason), so a
  // finished Run's Receipt is never missing that part.
  void finish_run(std::int64_t run_id, Time at, const std::vector<SkipCount>& skips);
  // Removes a Run none of whose Moves happened, with its Moves, so a pass that moved nothing leaves no record.
  // Refuses (throws) if any of its Moves is done.
  void forget_run(std::int64_t run_id);

  // Recovery (tickets 10 and 11). Every planned Move, of any kind of Run, oldest first; an undo Run's Move names the
  // Move it reverses, so settling it as done can go through mark_reversed.
  std::vector<UnfinishedMove> unfinished_moves();
  // Marks interrupted every running Run with no planned Move left, and returns their ids, oldest first. Called
  // under the Lock, after the Moves are settled, so it never catches a Run still at work, and a stop during
  // recovery leaves the Run running for the next recovery to finish.
  std::vector<std::int64_t> interrupt_settled_runs(Time at);

  // Review (ticket 11). A Move by its id, or nothing if there is none.
  std::optional<ReviewMove> move_for_review(std::int64_t move_id);
  // Marks a needs-review Move resolved, with the time: a person has looked. Never touches a file. Throws if the Move
  // does not need review or is already resolved.
  void resolve_review(std::int64_t move_id, Time at);
  // The original and destination paths of every needs-review Move not yet resolved: a file at any of them may be the
  // one whose outcome is unknown, so a Run leaves it alone until a person looks.
  std::vector<ReviewHold> paths_needing_review();

  // Status (ticket 12). The last error a Run met (such as a Source folder it may not read, or a rules file it could
  // not use), as lines of plain text exactly as they were (never escaped: `status` escapes them as it prints), with
  // its time. A later error replaces it.
  struct LastError {
    std::vector<std::string> lines;
    Time at;
  };
  void record_last_error(const std::vector<std::string>& lines, Time at);
  // Forgets the last error, once a Run has read every Source folder. Writes nothing when there is none.
  void clear_last_error();

  // The Backlog cutoff (ticket 13): files added before it are never moved. Nothing when there is none, so every idle
  // file is tidied.
  std::optional<Time> backlog_cutoff();
  // Saves at as the Backlog cutoff, unless one is already saved, which is kept (a later one would also freeze the
  // files that arrived since).
  void keep_backlog_cutoff(Time at);
  // Forgets the Backlog cutoff, so the Backlog is tidied like any other file. Writes nothing when there is none.
  void clear_backlog_cutoff();

  // Removes every finished sort Run before run_id all of whose Moves failed, with their Moves and Skip counts, so a
  // file the system keeps refusing leaves one such Run (the latest, which `status` shows), not one per timer pass.
  // Runs where anything happened, and interrupted Runs recovery kept, are never removed.
  void forget_earlier_failed_runs(std::int64_t run_id);

  // What `status` shows, read in one go so a Run being written meanwhile is seen whole or not at all.
  struct StatusRecord {
    struct LastRun {
      std::int64_t id = 0;
      RunKind kind = RunKind::sort;
      RunState state = RunState::running;
      Time started_at;
      std::int64_t moved = 0;           // done Moves, counting those an undo since put back
      std::int64_t undone = 0;          // of those, put back by an undo
      std::vector<MoveRecord> failed;   // its failed Moves, each with its reason
    };
    // The most recent Run, in any state, with a Move that happened or a Move the system refused (a failed Move whose
    // reason is failure_words, alone or followed by " (detail)").
    std::optional<LastRun> last_run;
    std::vector<MoveRecord> needs_review;  // every needs-review Move not yet resolved, oldest first
    std::optional<LastError> last_error;
  };
  StatusRecord status(const std::string& failure_words);

  // fix and Learned rules (ticket 14).
  // Adds an enabled Learned rule made by a fix Run and returns its id. In the same transaction every other enabled
  // Learned rule for that extension is switched off (and listed in switched_off), so at most one is on per extension.
  std::int64_t add_learned_rule(const std::string& extension, const std::filesystem::path& destination,
                                std::int64_t created_by_run, Time at, std::vector<LearnedRule>& switched_off);
  // Every Learned rule, on or off, oldest first.
  std::vector<LearnedRule> learned_rules();
  // The Learned rules a fix Run added, oldest first.
  std::vector<LearnedRule> learned_rules_added_by(std::int64_t run_id);
  // Switches a Learned rule on or off and returns it as it now is, or nothing if there is no such rule. Switching one
  // on switches off any other for the same extension (listed in switched_off).
  std::optional<LearnedRule> switch_learned_rule(std::int64_t id, bool on, std::vector<LearnedRule>& switched_off);

 private:
  // Read only by the Record, which answers in glossary words from them.
  friend class Record;
  // Every Run with a Move that is done, undone, or may have happened (planned or needs review), newest first, with
  // its Moves and Skip counts: what the Receipts are made from. A Run none of whose Moves happened is left out.
  std::vector<RunRecord> runs_newest_first();
  // The done Moves of sort and fix Runs whose file had this disk and inode, newest first: the candidates for "foldaway
  // moved this file". The caller checks that the file is still at the Move's destination.
  std::vector<MoveOfFile> done_moves_of_file(std::uint64_t disk, std::uint64_t inode);

  enum class IfMissing { create, fail };
  Database(const std::filesystem::path& path, IfMissing if_missing);
  void exec(const char* sql);
  void migrate(const std::filesystem::path& path);

  sqlite3* db_ = nullptr;
};

}  // namespace foldaway
