#pragma once
#include <chrono>
#include <filesystem>
#include <cstdint>
#include <string>
#include <vector>

#include "filesystem.hpp"

namespace foldaway {

// The Journal's words (GLOSSARY.md): a Run is one pass that changes files, and each of its Moves is one file's
// relocation. The Database stores them; the Mover writes them as it works.

enum class RunKind { sort };  // undo and fix Runs come with their tickets

enum class MoveState { planned, done, failed };  // needs-review and undone come with recovery and undo

// A Move as saved before its file is touched: the intent record.
struct PlannedMove {
  std::filesystem::path original;
  std::filesystem::path destination;  // the predicted path; replaced before each rename attempt if the name changes
  std::string rule_name;
  std::string rule_frozen;  // the Rule as it was, see frozen_rule()
  FileState identity;       // size, modified time, disk and inode when the Plan saw the file settled
};

// What a Run left alone for one Skip reason: how many items, and the first few of them by name (with any detail),
// saved with the Run because a rescan later cannot tell why a file was left alone.
struct SkipCount {
  static constexpr std::size_t kExamples = 3;
  std::string reason;                 // the Skip reason's words, as describe() gives them
  std::int64_t count = 0;
  std::vector<std::string> examples;  // at most kExamples, in Plan order
};

// A Move as read back from the Journal, for the Receipt.
struct MoveRecord {
  std::filesystem::path original;
  std::filesystem::path destination;
  std::string rule_name;
  std::string state;   // "planned", "done", "failed", ... as stored
  std::string reason;  // for a failed Move, why: the Skip reason's words, then any detail in brackets
};

// A Run as read back from the Journal, with its Moves (in the order they were planned) and its Skip counts.
struct RunRecord {
  std::int64_t id = 0;
  std::string kind;   // "sort", ... as stored
  std::string state;  // "running", "finished" or "interrupted"
  std::chrono::system_clock::time_point started_at;
  std::vector<MoveRecord> moves;
  std::vector<SkipCount> skips;
};

}  // namespace foldaway
