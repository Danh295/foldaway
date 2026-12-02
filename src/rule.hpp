#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace foldaway {

// One Rule from the rules file, already checked by Config. What Config guarantees to the RuleEngine:
//  - extensions are lowercase with no leading dot (matching a file's own name is the RuleEngine's job);
//  - destination is absolute, with "~/" already expanded and no ".." component;
//  - sizes and idle_hours are not negative, and min_size_bytes <= max_size_bytes when both are given;
//  - a Rule with no conditions at all is allowed and matches every file.
struct Rule {
  std::string name;
  std::filesystem::path destination;
  std::vector<std::string> extensions;      // empty = no extension condition; otherwise any one of these
  std::optional<std::string> name_glob;     // matched against the file's name
  std::optional<std::uint64_t> min_size_bytes;
  std::optional<std::uint64_t> max_size_bytes;
  std::optional<std::int64_t> idle_hours;    // this Rule's own idle time; empty = use the rules file's idle_hours
  int line = 0;                              // line of the [[rule]] in the rules file
  int destination_line = 0;                  // line of its destination, for problems found later
  std::optional<std::int64_t> learned_id;    // set for a Learned rule (from the database), never for the rules file's
};

// A Learned rule as the database keeps it (GLOSSARY.md): files with this extension go to this folder, unless a
// hand-written Rule matches first. It has no idle time of its own: the rules file's top-level one applies.
struct LearnedRule {
  std::int64_t id = 0;
  std::string extension;  // lowercase, no dot
  std::filesystem::path destination;
  bool enabled = true;
  std::int64_t created_by_run = 0;  // the fix Run that added it
};

// What the RuleEngine is told about one file. No path and no disk access: values only. Dates are not here: whether
// a file is idle is the Planner's question, asked after a Rule has matched.
struct FileDetails {
  std::string name;  // the file's name inside the Source folder, e.g. "report.final.pdf"
  std::uint64_t size_bytes = 0;
};

}  // namespace foldaway
