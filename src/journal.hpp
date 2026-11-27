#pragma once
#include <chrono>
#include <filesystem>
#include <string>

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

}  // namespace foldaway
