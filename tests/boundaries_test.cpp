// Checks two architecture rules from CLAUDE.md that are mechanical, so a test enforces them instead of prose:
//  - the Database is the only module that touches SQLite;
//  - only the Filesystem adapters change files (the Mover changes them through that seam).
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <string>
#include <vector>

namespace {

std::vector<std::string> files_matching(const std::regex& pattern, const std::set<std::string>& allowed) {
  std::vector<std::string> offenders;
  for (const auto& entry : std::filesystem::directory_iterator(FOLDAWAY_SOURCE_DIR "/src")) {
    const std::string name = entry.path().filename().string();
    if (allowed.contains(name)) continue;
    std::ifstream in(entry.path());
    std::string code;  // the file with its // comments removed, so prose about a rename does not count
    for (std::string line; std::getline(in, line);) code += line.substr(0, line.find("//")) + "\n";
    if (std::regex_search(code, pattern)) offenders.push_back(name);
  }
  return offenders;
}

TEST(Boundaries, OnlyTheDatabaseIncludesSqlite) {
  EXPECT_EQ(files_matching(std::regex(R"(#include\s*[<"]sqlite3\.h[>"])"), {"database.cpp"}),
            std::vector<std::string>{});
}

TEST(Boundaries, OnlyTheFilesystemAdaptersChangeFiles) {
  const std::regex changes_files(R"(\b(renamex_np|renameat|rename|mkdir|unlink|rmdir|truncate)\s*\()");
  EXPECT_EQ(files_matching(changes_files, {"filesystem.cpp", "fault_filesystem.cpp"}), std::vector<std::string>{});
}

}  // namespace
