#pragma once
#include <filesystem>
#include <iosfwd>
#include <string>

#include "planner.hpp"

namespace foldaway {

// `foldaway why <path or name>` (ticket 15): which Rule (or Learned rule, or `fix`) moved a file, in which Run and
// when, and why a file still in a Source folder is left alone.
//
// target is a path when it holds a "/" ("~/" is expanded, a relative path is taken from the working directory), and
// otherwise a bare name, which matches any Move or Source folder item with that name. Both compare names as a Mac
// disk does (letter case and accents folded).
//
// What it prints:
//  - every story of Moves that touched the file, oldest Move first: the Run, its time, the paths and the Rule. A fix
//    chain (a file foldaway moved, then `fix` moved again) is one story, found by any of its paths. A Move an undo
//    put back says "put back by Run N".
//  - for each matching item in a Source folder, what a fresh Plan (plan) says: the Skip reason with its detail and
//    Rule, or where the next Run would move it. A Learned rule whose destination cannot be used is named, with how
//    to turn it off: `run` leaves such files alone without a warning.
//
// Read only: it takes no Lock, runs no recovery and never makes a database; plan is made by the caller the same way
// as the dry run's, from rules (the Learned rules appended). Every name is printed through printable. Returns 0 when
// something was found, 1 otherwise.
int why_command(const std::filesystem::path& home, const Plan& plan, const RulesFile& rules, const std::string& target,
                std::ostream& out, std::ostream& err);

}  // namespace foldaway
