#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "rule.hpp"

namespace foldaway {

struct RulesFile {
  std::vector<std::filesystem::path> sources;  // Source folders, "~/" expanded
  std::vector<Rule> rules;                     // in file order
  std::int64_t idle_hours = 24;                // the idle time for a Rule that sets none of its own
};

// One thing wrong with the rules file. line 0 means "no line known".
struct Problem {
  int line = 0;
  std::string rule_name;  // empty when the problem is not about one Rule
  std::string message;
};

struct LoadResult {
  RulesFile file;
  std::vector<Problem> problems;
  bool ok() const { return problems.empty(); }
};

// Reads and checks the rules file, collecting every problem it can find (a TOML syntax error stops the check,
// because nothing after it can be trusted). Never changes the file.
LoadResult load_rules_file(const std::filesystem::path& path, const std::filesystem::path& home);

// The same check on rules-file text already in memory; source_name names it in TOML error messages.
LoadResult load_rules_text(const std::string& text, const std::string& source_name,
                           const std::filesystem::path& home);

// A frozen copy of a Rule as TOML text, kept with each Move so later edits to the rules file do not change what the
// record says. idle_hours is the idle time the Rule had in effect (its own, or the rules file's top-level one).
std::string frozen_rule(const Rule& rule, std::int64_t idle_hours);

// What a fix Move keeps in place of a frozen Rule: the folder the user chose, as TOML text.
std::string frozen_fix(const std::filesystem::path& folder);

// The text of the default rules file.
const char* default_rules_text();

// Writes the default rules file if none exists, never replacing an existing file. Returns true if it created one.
bool ensure_default_rules_file(const std::filesystem::path& path);

}  // namespace foldaway
