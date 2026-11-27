#pragma once
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace harness {

// One row of a query result: column name to its value as text ("" for NULL).
using Row = std::map<std::string, std::string>;

// Runs one read-only query on the database the program wrote, so a test can check what was recorded. Tests only:
// the program itself reaches SQLite through its Database module alone. Throws if the database file is missing or
// cannot be opened, or the query fails.
std::vector<Row> query(const std::filesystem::path& database, const std::string& sql);

// Runs SQL that changes the database (creating it if missing), so a test can set up a database the program then
// meets. Throws on failure.
void execute(const std::filesystem::path& database, const std::string& sql);

// The database's schema version (its user-version).
int user_version(const std::filesystem::path& database);

}  // namespace harness
