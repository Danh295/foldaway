// Checks architecture rules from CLAUDE.md and ADR 0007 that are mechanical, so a test enforces them instead of prose:
//  - the Database is the only module that touches SQLite;
//  - only the Session, the Record and the Mover reach the Database (every command goes through a Session);
//  - only the Filesystem adapters change files (the Mover changes them through that seam);
//  - no command module (Looking, Tidying, Record edits) reads standard input or writes to an output stream: each
//    returns a report, and the CLI adapter renders it and asks the questions;
//  - only the TUI's files (tui*.cpp and hpp) include FTXUI, and they never reach the Database, the Mover or a file.
#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <string>
#include <vector>

namespace {

// The source file with its // comments removed, so prose about a rename does not count.
std::string code_of(const std::filesystem::path& file) {
  std::ifstream in(file);
  std::string code;
  for (std::string line; std::getline(in, line);) code += line.substr(0, line.find("//")) + "\n";
  return code;
}

// The names of the files in src/ that the pattern matches, leaving out those for which allowed says yes.
template <typename Allowed>
std::vector<std::string> files_matching_unless(const std::regex& pattern, Allowed allowed) {
  std::vector<std::string> offenders;
  for (const auto& entry : std::filesystem::directory_iterator(FOLDAWAY_SOURCE_DIR "/src")) {
    const std::string name = entry.path().filename().string();
    if (allowed(name)) continue;
    if (std::regex_search(code_of(entry.path()), pattern)) offenders.push_back(name);
  }
  std::sort(offenders.begin(), offenders.end());
  return offenders;
}

std::vector<std::string> files_matching(const std::regex& pattern, const std::set<std::string>& allowed) {
  return files_matching_unless(pattern, [&](const std::string& name) { return allowed.contains(name); });
}

// The command modules (ADR 0007's command groups), by file name: looking, tidying and record_edits files, but not
// their *_text renderers, which belong to the CLI adapter.
bool is_command_module(const std::string& name) {
  static const std::regex command(R"(^(looking|tidying|record_edits)[a-z_]*\.(hpp|cpp)$)");
  static const std::regex text(R"(_text\.(hpp|cpp)$)");
  return std::regex_search(name, command) && !std::regex_search(name, text);
}

TEST(Boundaries, OnlyTheDatabaseIncludesSqlite) {
  EXPECT_EQ(files_matching(std::regex(R"(#include\s*[<"]sqlite3\.h[>"])"), {"database.cpp"}),
            std::vector<std::string>{});
}

TEST(Boundaries, OnlyTheSessionTheRecordAndTheMoverReachTheDatabase) {
  // The Database's header, or its class by name (DatabaseError, the error a Record read throws, is another word).
  const std::regex reaches_database(R"(#include\s*"database\.hpp"|\bDatabase\b)");
  const std::regex allowed(R"(^(database|session|record|mover(_[a-z]+)?)\.(hpp|cpp)$)");
  EXPECT_EQ(files_matching_unless(reaches_database,
                                  [&](const std::string& name) { return std::regex_search(name, allowed); }),
            std::vector<std::string>{});
}

TEST(Boundaries, NoCommandModuleReadsInputOrWritesOutput) {
  std::vector<std::string> commands;
  for (const auto& entry : std::filesystem::directory_iterator(FOLDAWAY_SOURCE_DIR "/src")) {
    if (is_command_module(entry.path().filename().string())) commands.push_back(entry.path().filename().string());
  }
  // So that renaming the command modules cannot quietly leave this test checking nothing.
  for (const char* expected : {"looking.cpp", "tidying.cpp", "tidying_questions.cpp", "tidying_fix.cpp",
                               "record_edits.cpp"}) {
    EXPECT_NE(std::find(commands.begin(), commands.end(), expected), commands.end()) << expected;
  }
  const std::regex streams(
      R"(\bstd::(cin|cout|cerr|clog|istream|ostream|iostream|getline)\b)"
      R"(|#include\s*<(iostream|istream|ostream|iosfwd|cstdio)>)"
      R"(|\b(printf|puts|fputs|scanf|getchar)\s*\()");
  EXPECT_EQ(files_matching_unless(streams, [](const std::string& name) { return !is_command_module(name); }),
            std::vector<std::string>{});
}

bool is_tui_file(const std::string& name) { return name.starts_with("tui"); }

TEST(Boundaries, OnlyTheTuiIncludesFtxui) {
  const std::regex ftxui(R"(#include\s*[<"]ftxui/)");
  EXPECT_EQ(files_matching_unless(ftxui, is_tui_file), std::vector<std::string>{});
  // So that renaming the TUI's files cannot quietly leave these tests checking nothing.
  EXPECT_NE(files_matching(ftxui, {}), std::vector<std::string>{});
}

TEST(Boundaries, TheTuiNeverNamesTheDatabaseOrChangesAFile) {
  const std::regex forbidden(
      R"(#include\s*"(database|mover|filesystem)\.hpp"|\b(Database|Mover|RealFilesystem|sqlite3\w*)\b)"
      R"(|\b(ofstream|fstream|fopen|open|write|creat|unlink|rmdir|mkdir|truncate|renamex_np|renameat)\s*\()"
      R"(|\b(ofstream|fstream)\b)"
      R"(|filesystem::(rename|remove|remove_all|create_\w+|copy\w*|resize_file|permissions|last_write_time)\b)");
  EXPECT_EQ(files_matching_unless(forbidden, [](const std::string& name) { return !is_tui_file(name); }),
            std::vector<std::string>{});
}

TEST(Boundaries, OnlyTheFilesystemAdaptersChangeFiles) {
  const std::regex changes_files(R"(\b(renamex_np|renameat|rename|mkdir|unlink|rmdir|truncate)\s*\()");
  EXPECT_EQ(files_matching(changes_files, {"filesystem.cpp", "fault_filesystem.cpp"}), std::vector<std::string>{});
}

}  // namespace
