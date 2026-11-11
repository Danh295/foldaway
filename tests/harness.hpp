#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace harness {

struct Result {
  int exit_status = -1;  // process exit code, or 128 + signal number if it was killed
  std::string out;
  std::string err;
};

// A throwaway world for one test: an empty Downloads folder and a database location that does
// not exist yet, both inside a fresh temporary directory that is removed when the Sandbox is destroyed.
class Sandbox {
 public:
  Sandbox();
  ~Sandbox();
  Sandbox(const Sandbox&) = delete;
  Sandbox& operator=(const Sandbox&) = delete;

  const std::filesystem::path& root() const { return root_; }
  std::filesystem::path downloads() const { return root_ / "Downloads"; }
  std::filesystem::path database_path() const { return root_ / "data" / "tidemark.db"; }
  // The program runs with HOME set to the sandbox root, so "~/Downloads" is downloads() and the rules file
  // lives at rules_path(). The real home folder is never reachable through the program's own paths.
  const std::filesystem::path& home() const { return root_; }
  std::filesystem::path rules_path() const { return root_ / ".config" / "tidemark" / "rules.toml"; }
  // Writes the rules file (creating its folders) so a test can start from a chosen file.
  void write_rules(const std::string& text) const;

  // Runs the tidemark program as a separate process with the sandbox root as its working directory
  // and as its HOME.
  Result run(const std::vector<std::string>& args) const;

 private:
  std::filesystem::path root_;
};

}  // namespace harness
