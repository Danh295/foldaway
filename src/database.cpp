#include "database.hpp"

#include <sqlite3.h>

#include <array>
#include <optional>
#include <string_view>

namespace foldaway {
namespace {

// The schema, as ordered migrations: entry N brings a database from version N to N + 1. Never edit one that has
// shipped; add a new one at the end. Each runs in its own transaction with the user-version bump.
constexpr std::array<std::string_view, 7> kMigrations{
    // 1: Runs and their Moves (ticket 06). Times are microseconds since 1970 (UTC).
    R"sql(
CREATE TABLE runs (
  id INTEGER PRIMARY KEY,
  kind TEXT NOT NULL CHECK (kind IN ('sort', 'undo', 'fix')),
  state TEXT NOT NULL CHECK (state IN ('running', 'finished', 'interrupted')),
  started_at INTEGER NOT NULL,
  finished_at INTEGER
);
CREATE TABLE moves (
  id INTEGER PRIMARY KEY,
  run_id INTEGER NOT NULL REFERENCES runs(id),
  original_path TEXT NOT NULL,
  destination_path TEXT NOT NULL,
  rule_name TEXT NOT NULL,
  rule_frozen TEXT NOT NULL,
  disk INTEGER NOT NULL,
  inode INTEGER NOT NULL,
  size_bytes INTEGER NOT NULL,
  modified_seconds INTEGER NOT NULL,
  modified_nanoseconds INTEGER NOT NULL,
  state TEXT NOT NULL CHECK (state IN ('planned', 'done', 'failed', 'needs_review', 'undone')),
  reason TEXT,
  planned_at INTEGER NOT NULL,
  done_at INTEGER,
  failed_at INTEGER
);
CREATE INDEX moves_by_run ON moves (run_id);
)sql",
    // 2: what each Run left alone, as a count per Skip reason with a few example names (ticket 07). The examples
    // are rows of their own, since a file name may hold any character.
    R"sql(
CREATE TABLE skip_counts (
  id INTEGER PRIMARY KEY,
  run_id INTEGER NOT NULL REFERENCES runs(id),
  reason TEXT NOT NULL,
  count INTEGER NOT NULL CHECK (count > 0)
);
CREATE INDEX skip_counts_by_run ON skip_counts (run_id);
CREATE TABLE skip_examples (
  skip_count_id INTEGER NOT NULL REFERENCES skip_counts(id),
  position INTEGER NOT NULL,
  name TEXT NOT NULL,
  PRIMARY KEY (skip_count_id, position)
);
)sql",
    // 3: the last error a Run met, such as a Source folder it was not allowed to read, with its time (ticket 09).
    // One row at most: a later error replaces it.
    R"sql(
CREATE TABLE last_error (
  id INTEGER PRIMARY KEY CHECK (id = 1),
  message TEXT NOT NULL,
  at INTEGER NOT NULL
);
)sql",
    // 4: undo (ticket 08). An undo Run's Move names the done Move it moves back; that Move becomes undone, with its
    // time, once the reverse Move is done. A Move whose outcome cannot be told gets the time it was flagged.
    R"sql(
ALTER TABLE moves ADD COLUMN reverses_move_id INTEGER REFERENCES moves(id);
ALTER TABLE moves ADD COLUMN undone_at INTEGER;
ALTER TABLE moves ADD COLUMN needs_review_at INTEGER;
CREATE INDEX moves_by_reversed ON moves (reverses_move_id);
)sql",
    // 5: review (ticket 11). A needs-review Move a person has marked resolved gets the time; its state stays
    // needs_review, so the history still shows that its outcome was unknown.
    R"sql(
ALTER TABLE moves ADD COLUMN resolved_at INTEGER;
)sql",
    // 6: fix and Learned rules (ticket 14). A fix Move's put-back path is where undo puts the file (where foldaway
    // first found it) when that is not its original path, which stays where the file was just before the fix, for
    // recovery. Such a fix Move names the Move it replaced (the one that put the file where fix found it); when undo
    // puts the file back, that Move (and any Move it replaced in turn) becomes undone, with the undo Run that did it.
    // A Learned rule sends files with one extension to one folder; it is kept apart from the rules file.
    R"sql(
ALTER TABLE moves ADD COLUMN put_back_path TEXT;
ALTER TABLE moves ADD COLUMN fixes_move_id INTEGER REFERENCES moves(id);
ALTER TABLE moves ADD COLUMN put_back_by_run INTEGER REFERENCES runs(id);
CREATE TABLE learned_rules (
  id INTEGER PRIMARY KEY,
  extension TEXT NOT NULL CHECK (extension <> ''),
  destination TEXT NOT NULL,
  enabled INTEGER NOT NULL CHECK (enabled IN (0, 1)),
  created_by_run INTEGER NOT NULL REFERENCES runs(id),
  created_at INTEGER NOT NULL
);
)sql",
    // 7: the Backlog cutoff (ticket 13). Saved when setup's Backlog question is answered No: a file already idle at
    // it is never moved. One row at most; none means every idle file is tidied.
    R"sql(
CREATE TABLE backlog_cutoff (
  id INTEGER PRIMARY KEY CHECK (id = 1),
  at INTEGER NOT NULL
);
)sql",
};

// An undo Run's Move that leaves the Move it reverses unsettled: still planned, or needing review and not resolved.
// Used inside "EXISTS (SELECT 1 FROM moves AS r WHERE r.reverses_move_id = moves.id AND <this>)".
#define FOLDAWAY_UNSETTLED_REVERSE \
  "(r.state = 'planned' OR (r.state = 'needs_review' AND r.resolved_at IS NULL))"


std::int64_t microseconds(Database::Time t) {
  return std::chrono::duration_cast<std::chrono::microseconds>(t.time_since_epoch()).count();
}

std::string kind_text(RunKind kind) { return std::string(word(kind)); }

// A stored word read back as its value. The schema's CHECKs allow only these words, so anything else is a damaged
// database.
template <typename Value, std::size_t N>
Value from_word(const std::string& text, const Value (&values)[N]) {
  for (const Value v : values) {
    if (word(v) == text) return v;
  }
  throw DatabaseError("database read failed: unknown word \"" + text + "\"");
}
RunKind run_kind_from(const std::string& text) {
  return from_word(text, {RunKind::sort, RunKind::undo, RunKind::fix});
}
RunState run_state_from(const std::string& text) {
  return from_word(text, {RunState::running, RunState::finished, RunState::interrupted});
}
MoveState move_state_from(const std::string& text) {
  return from_word(text, {MoveState::planned, MoveState::done, MoveState::failed, MoveState::needs_review,
                          MoveState::undone});
}

// One prepared statement, finalized when it goes out of scope.
class Statement {
 public:
  Statement(sqlite3* db, const char* sql) : db_(db) {
    if (sqlite3_prepare_v2(db, sql, -1, &statement_, nullptr) != SQLITE_OK) fail("prepare");
  }
  ~Statement() { sqlite3_finalize(statement_); }
  Statement(const Statement&) = delete;
  Statement& operator=(const Statement&) = delete;

  Statement& bind(int index, std::int64_t value) {
    if (sqlite3_bind_int64(statement_, index, value) != SQLITE_OK) fail("bind");
    return *this;
  }
  // Binds a number, or NULL when there is none.
  Statement& bind(int index, const std::optional<std::int64_t>& value) {
    if (value) return bind(index, *value);
    if (sqlite3_bind_null(statement_, index) != SQLITE_OK) fail("bind");
    return *this;
  }
  Statement& bind(int index, std::string_view text) {
    if (sqlite3_bind_text(statement_, index, text.data(), static_cast<int>(text.size()), SQLITE_TRANSIENT) !=
        SQLITE_OK) {
      fail("bind");
    }
    return *this;
  }
  // Makes the statement ready to run again with new values.
  void reset() {
    sqlite3_reset(statement_);
    sqlite3_clear_bindings(statement_);
  }
  // Runs a statement that returns no rows.
  void run() {
    if (sqlite3_step(statement_) != SQLITE_DONE) fail("write");
  }
  // Runs a statement that returns one whole number.
  std::int64_t one_number() {
    if (sqlite3_step(statement_) != SQLITE_ROW) fail("read");
    return sqlite3_column_int64(statement_, 0);
  }
  // Steps to the next row of a query: true while there is one.
  bool next_row() {
    const int status = sqlite3_step(statement_);
    if (status == SQLITE_ROW) return true;
    if (status != SQLITE_DONE) fail("read");
    return false;
  }
  std::int64_t number(int column) { return sqlite3_column_int64(statement_, column); }
  std::string text(int column) {
    const auto* bytes = reinterpret_cast<const char*>(sqlite3_column_text(statement_, column));
    return bytes ? std::string(bytes, static_cast<std::size_t>(sqlite3_column_bytes(statement_, column))) : "";
  }

 private:
  [[noreturn]] void fail(const char* what) {
    throw DatabaseError(std::string("database ") + what + " failed: " + sqlite3_errmsg(db_));
  }
  sqlite3* db_;
  sqlite3_stmt* statement_ = nullptr;
};

// A write transaction that rolls back unless committed, so an error midway leaves nothing half-saved.
class Transaction {
 public:
  explicit Transaction(sqlite3* db) : db_(db) { exec("BEGIN IMMEDIATE"); }
  ~Transaction() {
    if (!committed_) sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr);
  }
  Transaction(const Transaction&) = delete;
  Transaction& operator=(const Transaction&) = delete;
  void commit() {
    exec("COMMIT");
    committed_ = true;
  }

 private:
  void exec(const char* sql) {
    if (sqlite3_exec(db_, sql, nullptr, nullptr, nullptr) != SQLITE_OK) {
      throw DatabaseError(std::string("database ") + sql + " failed: " + sqlite3_errmsg(db_));
    }
  }
  sqlite3* db_;
  bool committed_ = false;
};

// Checks that a write changed exactly one row, so a write to a Move or Run that does not exist is not lost quietly.
void expect_one_change(sqlite3* db, const char* what) {
  if (sqlite3_changes(db) != 1) throw DatabaseError(std::string("database ") + what + " found no such record");
}

}  // namespace

int Database::schema_version() { return static_cast<int>(kMigrations.size()); }

Database::Database(const std::filesystem::path& path) : Database(path, IfMissing::create) {}

std::unique_ptr<Database> Database::open_existing(const std::filesystem::path& path) {
  std::error_code error;
  if (!std::filesystem::exists(path, error) && !error) return nullptr;
  // Opened without the create flag, so a file removed after the look is an error, never a new empty database.
  return std::unique_ptr<Database>(new Database(path, IfMissing::fail));
}

Database::Database(const std::filesystem::path& path, IfMissing if_missing) {
  const int flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_NOMUTEX |
                    (if_missing == IfMissing::create ? SQLITE_OPEN_CREATE : 0);
  if (sqlite3_open_v2(path.c_str(), &db_, flags, nullptr) != SQLITE_OK) {
    const std::string message = db_ ? sqlite3_errmsg(db_) : "out of memory";
    sqlite3_close(db_);
    db_ = nullptr;
    throw DatabaseError("cannot open the database at " + path.string() + ": " + message);
  }
  try {
    // A full sync on every commit: once a write returns, it is on disk even if the program stops right after.
    exec("PRAGMA synchronous = FULL");
    exec("PRAGMA foreign_keys = ON");
    // Only one file-changing command runs at a time (the Lock), but a reading command may hold the file briefly.
    sqlite3_busy_timeout(db_, 5000);
    migrate(path);
  } catch (...) {
    sqlite3_close(db_);
    db_ = nullptr;
    throw;
  }
}

Database::~Database() { sqlite3_close(db_); }

void Database::exec(const char* sql) {
  if (sqlite3_exec(db_, sql, nullptr, nullptr, nullptr) != SQLITE_OK) {
    throw DatabaseError(std::string("database setup failed: ") + sqlite3_errmsg(db_));
  }
}

void Database::migrate(const std::filesystem::path& path) {
  while (true) {
    // The version is read inside the transaction that would change it, so two programs cannot both apply a step.
    // An up-to-date database is the usual case: seen with a plain read, without taking the write lock, so a reading
    // command opening it never waits for a Run that is writing.
    if (Statement(db_, "PRAGMA user_version").one_number() == schema_version()) return;
    Transaction transaction(db_);
    const std::int64_t version = Statement(db_, "PRAGMA user_version").one_number();
    if (version < 0) {
      throw DatabaseError("the database at " + path.string() + " has an invalid schema version (" +
                          std::to_string(version) + "); it may be damaged.");
    }
    if (version > schema_version()) {
      throw DatabaseError("the database at " + path.string() + " has schema version " + std::to_string(version) +
                          ", newer than this foldaway knows (" + std::to_string(schema_version()) +
                          "). Upgrade foldaway to use it.");
    }
    if (version == schema_version()) return;  // the transaction rolls back, having changed nothing
    const std::string_view step = kMigrations[static_cast<std::size_t>(version)];
    const std::string sql = std::string(step) + "\nPRAGMA user_version = " + std::to_string(version + 1) + ";";
    char* message = nullptr;
    if (sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &message) != SQLITE_OK) {
      const std::string text = message ? message : sqlite3_errmsg(db_);
      sqlite3_free(message);
      throw DatabaseError("database migration to version " + std::to_string(version + 1) + " failed: " + text);
    }
    transaction.commit();
  }
}

std::int64_t Database::start_run(RunKind kind, Time at, const std::vector<PlannedMove>& moves,
                                 std::vector<std::int64_t>& move_ids) {
  Transaction transaction(db_);
  Statement(db_, "INSERT INTO runs (kind, state, started_at) VALUES (?, 'running', ?)")
      .bind(1, kind_text(kind))
      .bind(2, microseconds(at))
      .run();
  const std::int64_t run_id = sqlite3_last_insert_rowid(db_);
  std::vector<std::int64_t> ids;
  Statement row(db_,
                "INSERT INTO moves (run_id, original_path, destination_path, rule_name, rule_frozen, disk, inode, "
                "size_bytes, modified_seconds, modified_nanoseconds, state, planned_at, reverses_move_id, "
                "put_back_path, fixes_move_id) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 'planned', ?, ?, ?, ?)");
  for (const PlannedMove& m : moves) {
    row.reset();
    // SQLite keeps whole numbers signed; disk and inode numbers are stored as the same 64 bits.
    row.bind(1, run_id)
        .bind(2, m.original.native())
        .bind(3, m.destination.native())
        .bind(4, m.rule_name)
        .bind(5, m.rule_frozen)
        .bind(6, static_cast<std::int64_t>(m.identity.disk))
        .bind(7, static_cast<std::int64_t>(m.identity.inode))
        .bind(8, static_cast<std::int64_t>(m.identity.size_bytes))
        .bind(9, m.identity.modified_seconds)
        .bind(10, m.identity.modified_nanoseconds)
        .bind(11, microseconds(at))
        .bind(12, m.reverses);
    if (m.put_back) {
      row.bind(13, m.put_back->native());
    } else {
      row.bind(13, std::optional<std::int64_t>());  // NULL: undo puts the file back at its original path
    }
    row.bind(14, m.fixes);
    row.run();
    ids.push_back(sqlite3_last_insert_rowid(db_));
  }
  transaction.commit();
  move_ids = std::move(ids);
  return run_id;
}

void Database::set_destination(std::int64_t move_id, const std::filesystem::path& destination) {
  Statement(db_, "UPDATE moves SET destination_path = ? WHERE id = ? AND state = 'planned'")
      .bind(1, destination.native())
      .bind(2, move_id)
      .run();
  expect_one_change(db_, "update of a Move's destination");
}

void Database::mark_done(std::int64_t move_id, Time at) {
  Statement(db_, "UPDATE moves SET state = 'done', done_at = ? WHERE id = ? AND state = 'planned'")
      .bind(1, microseconds(at))
      .bind(2, move_id)
      .run();
  expect_one_change(db_, "marking a Move done");
}

void Database::mark_failed(std::int64_t move_id, const std::string& reason, Time at) {
  Statement(db_, "UPDATE moves SET state = 'failed', reason = ?, failed_at = ? WHERE id = ? AND state = 'planned'")
      .bind(1, reason)
      .bind(2, microseconds(at))
      .bind(3, move_id)
      .run();
  expect_one_change(db_, "marking a Move failed");
}

void Database::mark_needs_review(std::int64_t move_id, const std::string& reason, Time at) {
  Statement(db_,
            "UPDATE moves SET state = 'needs_review', reason = ?, needs_review_at = ? "
            "WHERE id = ? AND state = 'planned'")
      .bind(1, reason)
      .bind(2, microseconds(at))
      .bind(3, move_id)
      .run();
  expect_one_change(db_, "marking a Move needs review");
}

void Database::mark_reversed(std::int64_t reverse_move_id, std::int64_t original_move_id, Time at) {
  Transaction transaction(db_);
  Statement(db_,
            "UPDATE moves SET state = 'done', done_at = ? WHERE id = ? AND state = 'planned' AND reverses_move_id = ?")
      .bind(1, microseconds(at))
      .bind(2, reverse_move_id)
      .bind(3, original_move_id)
      .run();
  expect_one_change(db_, "marking a reverse Move done");
  Statement(db_, "UPDATE moves SET state = 'undone', undone_at = ? WHERE id = ? AND state = 'done'")
      .bind(1, microseconds(at))
      .bind(2, original_move_id)
      .run();
  expect_one_change(db_, "marking a Move undone");
  // A fix Move put back where foldaway first found the file also settles the Move it replaced, and any Move that one
  // replaced in turn, as put back by this undo Run: they are where the file was before, so it is back as if none of
  // them happened (ticket 14, user decision). One that is no longer done is left as it is.
  Statement(db_,
            "WITH RECURSIVE replaced(id) AS (SELECT fixes_move_id FROM moves WHERE id = ?1 UNION "
            "SELECT m.fixes_move_id FROM moves AS m JOIN replaced ON m.id = replaced.id) "
            "UPDATE moves SET state = 'undone', undone_at = ?2, "
            "put_back_by_run = (SELECT run_id FROM moves WHERE id = ?3) "
            "WHERE state = 'done' AND id IN (SELECT id FROM replaced WHERE id IS NOT NULL)")
      .bind(1, original_move_id)
      .bind(2, microseconds(at))
      .bind(3, reverse_move_id)
      .run();
  transaction.commit();
}

std::optional<RunKind> Database::run_kind(std::int64_t run_id) {
  Statement row(db_, "SELECT kind FROM runs WHERE id = ?");
  row.bind(1, run_id);
  if (!row.next_row()) return std::nullopt;
  return run_kind_from(row.text(0));
}

std::optional<std::int64_t> Database::latest_undoable_run() {
  // A done Move counts only if no earlier undo of it is unsettled: such a Move is never moved back again until it is
  // settled, so a Run holding only those would stop every bare `undo` from reaching the Runs before it.
  Statement row(db_,
                "SELECT id FROM runs WHERE kind IN ('sort', 'fix') AND EXISTS "
                "(SELECT 1 FROM moves WHERE moves.run_id = runs.id AND moves.state = 'done' AND NOT EXISTS "
                "(SELECT 1 FROM moves AS r WHERE r.reverses_move_id = moves.id AND " FOLDAWAY_UNSETTLED_REVERSE
                ")) ORDER BY id DESC LIMIT 1");
  if (!row.next_row()) return std::nullopt;
  return row.number(0);
}

UndoableMoves Database::undoable_moves(std::int64_t run_id) {
  // A done Move that an earlier undo was moving back when it stopped (its reverse Move still planned or needing
  // review) may already be back where it came from, so it counts as unsettled, not as done. A needs-review Move a
  // person resolved is settled: its own is not listed, and a resolved reverse Move leaves its Move undoable again.
  Statement rows(db_,
                 "SELECT id, original_path, destination_path, rule_name, rule_frozen, disk, inode, size_bytes, "
                 "modified_seconds, modified_nanoseconds, state, EXISTS (SELECT 1 FROM moves AS r WHERE "
                 "r.reverses_move_id = moves.id AND " FOLDAWAY_UNSETTLED_REVERSE "), "
                 "coalesce(put_back_path, original_path) "
                 "FROM moves WHERE run_id = ? AND (state IN ('done', 'planned') OR "
                 "(state = 'needs_review' AND resolved_at IS NULL)) ORDER BY id");
  rows.bind(1, run_id);
  UndoableMoves found;
  while (rows.next_row()) {
    const std::string state = rows.text(10);
    if (state != "done" || rows.number(11) != 0) {
      using Why = UnsettledMove::Why;
      const Why why = state == "planned" ? Why::never_finished
                      : state == "needs_review" ? Why::needs_review
                                                : Why::undo_unsettled;
      found.unsettled.push_back({rows.number(0), rows.text(1), rows.text(2), why});
      continue;
    }
    DoneMove m;
    m.id = rows.number(0);
    m.original = rows.text(1);
    m.put_back = rows.text(12);
    m.destination = rows.text(2);
    m.rule_name = rows.text(3);
    m.rule_frozen = rows.text(4);
    m.identity.disk = static_cast<std::uint64_t>(rows.number(5));
    m.identity.inode = static_cast<std::uint64_t>(rows.number(6));
    m.identity.size_bytes = static_cast<std::uint64_t>(rows.number(7));
    m.identity.modified_seconds = rows.number(8);
    m.identity.modified_nanoseconds = rows.number(9);
    found.done.push_back(std::move(m));
  }
  return found;
}

void Database::finish_run(std::int64_t run_id, Time at, const std::vector<SkipCount>& skips) {
  Transaction transaction(db_);
  Statement(db_, "UPDATE runs SET state = 'finished', finished_at = ? WHERE id = ? AND state = 'running'")
      .bind(1, microseconds(at))
      .bind(2, run_id)
      .run();
  expect_one_change(db_, "finishing a Run");
  Statement count(db_, "INSERT INTO skip_counts (run_id, reason, count) VALUES (?, ?, ?)");
  Statement example(db_, "INSERT INTO skip_examples (skip_count_id, position, name) VALUES (?, ?, ?)");
  for (const SkipCount& skip : skips) {
    count.reset();
    count.bind(1, run_id).bind(2, skip.reason).bind(3, skip.count).run();
    const std::int64_t id = sqlite3_last_insert_rowid(db_);
    for (std::size_t i = 0; i < skip.examples.size(); ++i) {
      example.reset();
      example.bind(1, id).bind(2, static_cast<std::int64_t>(i)).bind(3, skip.examples[i]).run();
    }
  }
  transaction.commit();
}

void Database::forget_run(std::int64_t run_id) {
  Transaction transaction(db_);
  const std::int64_t done = Statement(db_, "SELECT count(*) FROM moves WHERE run_id = ? AND state <> 'failed'")
                                .bind(1, run_id)
                                .one_number();
  if (done != 0) throw DatabaseError("refusing to forget a Run that has Moves which may have happened");
  Statement(db_,
            "DELETE FROM skip_examples WHERE skip_count_id IN (SELECT id FROM skip_counts WHERE run_id = ?)")
      .bind(1, run_id)
      .run();
  Statement(db_, "DELETE FROM skip_counts WHERE run_id = ?").bind(1, run_id).run();
  Statement(db_, "DELETE FROM moves WHERE run_id = ?").bind(1, run_id).run();
  Statement(db_, "DELETE FROM runs WHERE id = ?").bind(1, run_id).run();
  expect_one_change(db_, "forgetting a Run");
  transaction.commit();
}

std::vector<UnfinishedMove> Database::unfinished_moves() {
  Statement rows(db_,
                 "SELECT id, run_id, original_path, destination_path, disk, inode, size_bytes, modified_seconds, "
                 "modified_nanoseconds, reverses_move_id FROM moves WHERE state = 'planned' ORDER BY id");
  std::vector<UnfinishedMove> found;
  while (rows.next_row()) {
    UnfinishedMove m;
    m.id = rows.number(0);
    m.run_id = rows.number(1);
    m.original = rows.text(2);
    m.destination = rows.text(3);
    m.identity.disk = static_cast<std::uint64_t>(rows.number(4));
    m.identity.inode = static_cast<std::uint64_t>(rows.number(5));
    m.identity.size_bytes = static_cast<std::uint64_t>(rows.number(6));
    m.identity.modified_seconds = rows.number(7);
    m.identity.modified_nanoseconds = rows.number(8);
    if (!rows.text(9).empty()) m.reverses = rows.number(9);
    found.push_back(std::move(m));
  }
  return found;
}

std::vector<std::int64_t> Database::interrupt_settled_runs(Time at) {
  // Looked for first, without the write lock, so recovery with nothing to settle writes nothing (a database that
  // cannot be written then fails where the Run first writes, as before). The Lock keeps any Run from starting
  // meanwhile.
  std::vector<std::int64_t> ids;
  Statement rows(db_,
                 "SELECT id FROM runs WHERE state = 'running' AND NOT EXISTS "
                 "(SELECT 1 FROM moves WHERE moves.run_id = runs.id AND moves.state = 'planned') ORDER BY id");
  while (rows.next_row()) ids.push_back(rows.number(0));
  if (ids.empty()) return ids;
  Transaction transaction(db_);
  Statement mark(db_, "UPDATE runs SET state = 'interrupted', finished_at = ? WHERE id = ? AND state = 'running'");
  for (const std::int64_t id : ids) {
    mark.reset();
    mark.bind(1, microseconds(at)).bind(2, id).run();
    expect_one_change(db_, "marking a Run interrupted");
  }
  transaction.commit();
  return ids;
}

std::optional<ReviewMove> Database::move_for_review(std::int64_t move_id) {
  Statement row(db_,
                "SELECT m.id, m.run_id, m.state, m.resolved_at IS NOT NULL, m.original_path, m.destination_path, "
                "o.run_id, coalesce(o.state, '') FROM moves AS m LEFT JOIN moves AS o ON o.id = m.reverses_move_id "
                "WHERE m.id = ?");
  row.bind(1, move_id);
  if (!row.next_row()) return std::nullopt;
  ReviewMove m;
  m.id = row.number(0);
  m.run_id = row.number(1);
  m.state = move_state_from(row.text(2));
  m.resolved = row.number(3) != 0;
  m.original = row.text(4);
  m.destination = row.text(5);
  if (!row.text(6).empty()) {
    m.reversed_run = row.number(6);
    m.reversed_state = move_state_from(row.text(7));
  }
  return m;
}

void Database::resolve_review(std::int64_t move_id, Time at) {
  Statement(db_,
            "UPDATE moves SET resolved_at = ? WHERE id = ? AND state = 'needs_review' AND resolved_at IS NULL")
      .bind(1, microseconds(at))
      .bind(2, move_id)
      .run();
  expect_one_change(db_, "marking a Move resolved");
}

std::vector<ReviewHold> Database::paths_needing_review() {
  Statement rows(db_,
                 "SELECT id, original_path, destination_path FROM moves "
                 "WHERE state = 'needs_review' AND resolved_at IS NULL ORDER BY id");
  std::vector<ReviewHold> holds;
  while (rows.next_row()) {
    holds.push_back({rows.text(1), rows.number(0)});
    holds.push_back({rows.text(2), rows.number(0)});
  }
  return holds;
}

// The lines of the last error are kept in its one message, apart by a NUL character: one cannot be part of a path or
// of the system's error words, so a line holding a line break stays one line.
constexpr char kLineSeparator = '\0';

void Database::record_last_error(const std::vector<std::string>& lines, Time at) {
  std::string message;
  for (std::size_t i = 0; i < lines.size(); ++i) {
    if (i > 0) message += kLineSeparator;
    message += lines[i];
  }
  Statement(db_, "INSERT OR REPLACE INTO last_error (id, message, at) VALUES (1, ?, ?)")
      .bind(1, std::string_view(message))
      .bind(2, microseconds(at))
      .run();
}

void Database::clear_last_error() {
  // Looked for first, so a Run with nothing to record writes nothing.
  if (Statement(db_, "SELECT count(*) FROM last_error").one_number() == 0) return;
  Statement(db_, "DELETE FROM last_error").run();
}

std::optional<Database::Time> Database::backlog_cutoff() {
  Statement row(db_, "SELECT at FROM backlog_cutoff WHERE id = 1");
  if (!row.next_row()) return std::nullopt;
  return Time(std::chrono::microseconds(row.number(0)));
}

void Database::keep_backlog_cutoff(Time at) {
  // An existing cutoff is kept: moving it later would freeze files that arrived since.
  Statement(db_, "INSERT OR IGNORE INTO backlog_cutoff (id, at) VALUES (1, ?)").bind(1, microseconds(at)).run();
}

void Database::clear_backlog_cutoff() {
  if (!backlog_cutoff()) return;
  Statement(db_, "DELETE FROM backlog_cutoff").run();
}

void Database::forget_earlier_failed_runs(std::int64_t run_id) {
  // Looked for first, without the write lock, so the usual case (none) writes nothing.
  std::vector<std::int64_t> ids;
  Statement rows(db_,
                 "SELECT id FROM runs WHERE id < ? AND kind = 'sort' AND state = 'finished' AND NOT EXISTS "
                 "(SELECT 1 FROM moves WHERE moves.run_id = runs.id AND moves.state <> 'failed') ORDER BY id");
  rows.bind(1, run_id);
  while (rows.next_row()) ids.push_back(rows.number(0));
  for (const std::int64_t id : ids) forget_run(id);
}

Database::StatusRecord Database::status(const std::string& failure_words) {
  if (sqlite3_exec(db_, "BEGIN", nullptr, nullptr, nullptr) != SQLITE_OK) {
    throw DatabaseError(std::string("database read failed: ") + sqlite3_errmsg(db_));
  }
  struct EndRead {
    sqlite3* db;
    ~EndRead() { sqlite3_exec(db, "COMMIT", nullptr, nullptr, nullptr); }
  } end{db_};

  StatusRecord status;
  Statement run(db_,
                "SELECT id, kind, state, started_at, "
                "(SELECT count(*) FROM moves WHERE run_id = runs.id AND state IN ('done', 'undone')), "
                "(SELECT count(*) FROM moves WHERE run_id = runs.id AND state = 'undone') FROM runs WHERE EXISTS "
                "(SELECT 1 FROM moves WHERE moves.run_id = runs.id AND (moves.state IN ('done', 'undone') OR "
                "(moves.state = 'failed' AND (moves.reason = ?1 OR "
                "substr(moves.reason, 1, length(?1) + 2) = ?1 || ' (')))) "
                "ORDER BY id DESC LIMIT 1");
  run.bind(1, std::string_view(failure_words));
  if (run.next_row()) {
    StatusRecord::LastRun last;
    last.id = run.number(0);
    last.kind = run_kind_from(run.text(1));
    last.state = run_state_from(run.text(2));
    last.started_at = Time(std::chrono::microseconds(run.number(3)));
    last.moved = run.number(4);
    last.undone = run.number(5);
    Statement failed(db_,
                     "SELECT id, original_path, destination_path, rule_name, coalesce(reason, '') FROM moves "
                     "WHERE run_id = ? AND state = 'failed' ORDER BY id");
    failed.bind(1, last.id);
    while (failed.next_row()) {
      last.failed.push_back({failed.number(0), failed.text(1), failed.text(2), failed.text(3), MoveState::failed,
                             failed.text(4), std::nullopt, false});
    }
    status.last_run = std::move(last);
  }
  Statement review(db_,
                   "SELECT id, original_path, destination_path, rule_name, coalesce(reason, '') FROM moves "
                   "WHERE state = 'needs_review' AND resolved_at IS NULL ORDER BY id");
  while (review.next_row()) {
    status.needs_review.push_back({review.number(0), review.text(1), review.text(2), review.text(3),
                                   MoveState::needs_review, review.text(4), std::nullopt, false});
  }
  Statement error(db_, "SELECT message, at FROM last_error WHERE id = 1");
  if (error.next_row()) {
    LastError last;
    const std::string message = error.text(0);
    std::size_t start = 0;
    while (true) {
      const std::size_t end = message.find(kLineSeparator, start);
      last.lines.push_back(message.substr(start, end == std::string::npos ? std::string::npos : end - start));
      if (end == std::string::npos) break;
      start = end + 1;
    }
    last.at = Time(std::chrono::microseconds(error.number(1)));
    status.last_error = std::move(last);
  }
  return status;
}

std::vector<RunRecord> Database::runs_newest_first() {
  // One read transaction, so a Run being written meanwhile is seen whole or not at all.
  if (sqlite3_exec(db_, "BEGIN", nullptr, nullptr, nullptr) != SQLITE_OK) {
    throw DatabaseError(std::string("database read failed: ") + sqlite3_errmsg(db_));
  }
  struct EndRead {
    sqlite3* db;
    ~EndRead() { sqlite3_exec(db, "COMMIT", nullptr, nullptr, nullptr); }
  } end{db_};

  std::vector<RunRecord> runs;
  Statement run_rows(db_,
                     "SELECT id, kind, state, started_at, (SELECT o.run_id FROM moves AS r JOIN moves AS o "
                     "ON o.id = r.reverses_move_id WHERE r.run_id = runs.id LIMIT 1) FROM runs WHERE EXISTS "
                     "(SELECT 1 FROM moves WHERE moves.run_id = runs.id AND "
                     "moves.state IN ('done', 'planned', 'needs_review', 'undone')) "
                     "ORDER BY id DESC");
  while (run_rows.next_row()) {
    RunRecord run;
    run.id = run_rows.number(0);
    run.kind = run_kind_from(run_rows.text(1));
    run.state = run_state_from(run_rows.text(2));
    run.started_at = Time(std::chrono::microseconds(run_rows.number(3)));
    if (run.kind == RunKind::undo && !run_rows.text(4).empty()) run.undid = run_rows.number(4);
    runs.push_back(std::move(run));
  }
  Statement move_rows(db_,
                      "SELECT original_path, destination_path, rule_name, state, coalesce(reason, ''), "
                      "coalesce((SELECT r.run_id FROM moves AS r WHERE r.reverses_move_id = moves.id AND "
                      "r.state = 'done' LIMIT 1), put_back_by_run), id, resolved_at IS NOT NULL FROM moves WHERE run_id = ? ORDER BY id");
  Statement skip_rows(db_, "SELECT id, reason, count FROM skip_counts WHERE run_id = ? ORDER BY id");
  Statement example_rows(db_, "SELECT name FROM skip_examples WHERE skip_count_id = ? ORDER BY position");
  for (RunRecord& run : runs) {
    move_rows.reset();
    move_rows.bind(1, run.id);
    while (move_rows.next_row()) {
      MoveRecord m{move_rows.number(6), move_rows.text(0), move_rows.text(1), move_rows.text(2),
                   move_state_from(move_rows.text(3)),
                   move_rows.text(4), std::nullopt, move_rows.number(7) != 0};
      if (!move_rows.text(5).empty()) m.put_back_by = move_rows.number(5);
      run.moves.push_back(std::move(m));
    }
    skip_rows.reset();
    skip_rows.bind(1, run.id);
    while (skip_rows.next_row()) {
      SkipCount skip{.reason = skip_rows.text(1), .count = skip_rows.number(2), .examples = {}};
      example_rows.reset();
      example_rows.bind(1, skip_rows.number(0));
      while (example_rows.next_row()) skip.examples.push_back(example_rows.text(0));
      run.skips.push_back(std::move(skip));
    }
  }
  return runs;
}

// fix and Learned rules (ticket 14).

std::vector<MoveOfFile> Database::done_moves_of_file(std::uint64_t disk, std::uint64_t inode) {
  // Undo Runs' Moves are left out: a file an undo put back is where foldaway found it, not where foldaway put it.
  Statement rows(db_,
                 "SELECT moves.id, run_id, original_path, coalesce(put_back_path, original_path), destination_path, "
                 "rule_name FROM moves JOIN runs ON runs.id = moves.run_id WHERE runs.kind IN ('sort', 'fix') AND "
                 "moves.state = 'done' AND disk = ? AND inode = ? ORDER BY moves.id DESC");
  rows.bind(1, static_cast<std::int64_t>(disk)).bind(2, static_cast<std::int64_t>(inode));
  std::vector<MoveOfFile> found;
  while (rows.next_row()) {
    found.push_back({rows.number(0), rows.number(1), rows.text(2), rows.text(3), rows.text(4), rows.text(5)});
  }
  return found;
}

namespace {

std::vector<LearnedRule> read_learned_rules(sqlite3* db, const char* sql, std::optional<std::int64_t> value) {
  Statement rows(db, sql);
  if (value) rows.bind(1, *value);
  std::vector<LearnedRule> found;
  while (rows.next_row()) {
    found.push_back({rows.number(0), rows.text(1), rows.text(2), rows.number(3) != 0, rows.number(4)});
  }
  return found;
}

constexpr const char* kLearnedColumns = "SELECT id, extension, destination, enabled, created_by_run FROM learned_rules ";

// Switches off every other Learned rule for the same extension as rule id, so at most one is on per extension.
// Returns them. Inside the caller's transaction.
std::vector<LearnedRule> switch_off_others(sqlite3* db, std::int64_t id, const std::string& extension) {
  std::vector<LearnedRule> off;
  Statement find(db, (std::string(kLearnedColumns) + "WHERE enabled = 1 AND id <> ? AND extension = ? ORDER BY id")
                         .c_str());
  find.bind(1, id).bind(2, extension);
  while (find.next_row()) {
    off.push_back({find.number(0), find.text(1), find.text(2), false, find.number(4)});
  }
  Statement(db, "UPDATE learned_rules SET enabled = 0 WHERE enabled = 1 AND id <> ? AND extension = ?")
      .bind(1, id)
      .bind(2, extension)
      .run();
  return off;
}

}  // namespace

std::int64_t Database::add_learned_rule(const std::string& extension, const std::filesystem::path& destination,
                                        std::int64_t created_by_run, Time at, std::vector<LearnedRule>& switched_off) {
  Transaction transaction(db_);
  Statement(db_,
            "INSERT INTO learned_rules (extension, destination, enabled, created_by_run, created_at) "
            "VALUES (?, ?, 1, ?, ?)")
      .bind(1, extension)
      .bind(2, destination.native())
      .bind(3, created_by_run)
      .bind(4, microseconds(at))
      .run();
  const std::int64_t id = sqlite3_last_insert_rowid(db_);
  std::vector<LearnedRule> off = switch_off_others(db_, id, extension);
  transaction.commit();
  switched_off = std::move(off);
  return id;
}

std::vector<LearnedRule> Database::learned_rules() {
  return read_learned_rules(db_, (std::string(kLearnedColumns) + "ORDER BY id").c_str(), std::nullopt);
}

std::vector<LearnedRule> Database::learned_rules_added_by(std::int64_t run_id) {
  return read_learned_rules(db_, (std::string(kLearnedColumns) + "WHERE created_by_run = ? ORDER BY id").c_str(),
                            run_id);
}

std::optional<LearnedRule> Database::switch_learned_rule(std::int64_t id, bool on,
                                                         std::vector<LearnedRule>& switched_off) {
  Transaction transaction(db_);
  std::vector<LearnedRule> rule =
      read_learned_rules(db_, (std::string(kLearnedColumns) + "WHERE id = ?").c_str(), id);
  if (rule.empty()) return std::nullopt;
  Statement(db_, "UPDATE learned_rules SET enabled = ? WHERE id = ?").bind(1, on ? 1 : 0).bind(2, id).run();
  std::vector<LearnedRule> off;
  if (on) off = switch_off_others(db_, id, rule[0].extension);
  transaction.commit();
  rule[0].enabled = on;
  switched_off = std::move(off);
  return rule[0];
}

}  // namespace foldaway
