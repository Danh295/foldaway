#include "database.hpp"

#include <sqlite3.h>

#include <array>
#include <string_view>

namespace foldaway {
namespace {

// The schema, as ordered migrations: entry N brings a database from version N to N + 1. Never edit one that has
// shipped; add a new one at the end. Each runs in its own transaction with the user-version bump.
constexpr std::array<std::string_view, 3> kMigrations{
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
};

std::int64_t microseconds(Database::Time t) {
  return std::chrono::duration_cast<std::chrono::microseconds>(t.time_since_epoch()).count();
}

const char* kind_text(RunKind kind) {
  switch (kind) {
    case RunKind::sort: return "sort";
  }
  return "sort";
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
                "size_bytes, modified_seconds, modified_nanoseconds, state, planned_at) "
                "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 'planned', ?)");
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
        .run();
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

void Database::record_last_error(const std::string& message, Time at) {
  Statement(db_, "INSERT OR REPLACE INTO last_error (id, message, at) VALUES (1, ?, ?)")
      .bind(1, message)
      .bind(2, microseconds(at))
      .run();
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
                     "SELECT id, kind, state, started_at FROM runs WHERE EXISTS "
                     "(SELECT 1 FROM moves WHERE moves.run_id = runs.id AND moves.state IN ('done', 'planned')) "
                     "ORDER BY id DESC");
  while (run_rows.next_row()) {
    RunRecord run;
    run.id = run_rows.number(0);
    run.kind = run_rows.text(1);
    run.state = run_rows.text(2);
    run.started_at = Time(std::chrono::microseconds(run_rows.number(3)));
    runs.push_back(std::move(run));
  }
  Statement move_rows(db_,
                      "SELECT original_path, destination_path, rule_name, state, coalesce(reason, '') FROM moves WHERE run_id = ? "
                      "ORDER BY id");
  Statement skip_rows(db_, "SELECT id, reason, count FROM skip_counts WHERE run_id = ? ORDER BY id");
  Statement example_rows(db_, "SELECT name FROM skip_examples WHERE skip_count_id = ? ORDER BY position");
  for (RunRecord& run : runs) {
    move_rows.reset();
    move_rows.bind(1, run.id);
    while (move_rows.next_row()) {
      run.moves.push_back(
          {move_rows.text(0), move_rows.text(1), move_rows.text(2), move_rows.text(3), move_rows.text(4)});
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

}  // namespace foldaway
