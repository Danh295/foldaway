#pragma once
#include <filesystem>
#include <string>
#include <vector>

#include "config.hpp"
#include "database.hpp"
#include "record.hpp"
#include "filesystem.hpp"

namespace foldaway {

// The Rules module: the finished Rules for each purpose, with problems and notices as values the CLI formats. The
// Config parser underneath only turns text into a rules file plus problems; the missing-file policy, foldaway's own
// data folder and the Learned-rule step live here.
//
// It works in steps, because the commands need things in between (a Run takes the Lock before it can leave out the
// data folder, which taking the Lock may have just made; the Learned rules need the database, opened only once the
// rules file is known to be usable):
//   1. read: the rules file under the purpose's missing-file policy;
//   2. leave_out_own_data_folder: once the data folder is where it will be;
//   3. add_learned_rules: from the Session's database, last, so they lose every tie.
enum class RulesPurpose {
  run,      // a Run: no rules file means refuse; Learned rules added
  fix,      // `fix`: no rules file means refuse; no Learned rules (it reads them itself, as today)
  preview,  // the dry run, `why`, `unsorted`: no rules file means the default Rules in memory, writing nothing
  check,    // `rules check`: make the default rules file if there is none; the data folder is not left out
  setup,    // `start`: make the default rules file if there is none; Learned rules added
};

// Something to tell the user that does not stop the command.
struct RulesNotice {
  enum class Kind {
    created_default_file,  // path: the rules file, just made (check and setup)
    using_default_rules,   // path: the rules file, missing (preview); the default Rules are used in memory
    data_folder_left_out,  // path: the Source folder, as the rules file names it, that is foldaway's own data folder
  };
  Kind kind;
  std::filesystem::path path;
};

// What a command that needs the rules file says when there is none: plain text, not escaped.
std::string no_rules_file_text(const std::filesystem::path& path);

class Rules {
 public:
  // Step 1. Reads the rules file at rules_file_path(home) for purpose:
  //  - run and fix: no rules file (nothing at its path, not even a broken link) is a problem: files are moved only by
  //    Rules the user has a file for;
  //  - preview: no rules file means the default Rules, in memory, with a notice; nothing is written;
  //  - check and setup: the default rules file is made when there is none (never replacing one), with a notice, and a
  //    Rule whose destination is at or below foldaway's data folder (by any spelling or link) is a problem.
  // Never throws: a rules file that cannot be used comes back with problems.
  static Rules read(const std::filesystem::path& home, RulesPurpose purpose);

  // Whether the Rules can be used: there are no problems.
  bool usable() const { return problems_.empty(); }

  // Why the Rules cannot be used, as plain lines (not escaped), in today's order: each problem in the rules file
  // ("<path>:<line>: Rule \"<name>\": <message>"), then a count; or one line for a missing or unmakeable file. The CLI
  // prints each one escaped; a timer Run saves them as the last error.
  const std::vector<std::string>& problems() const { return problems_; }

  // What reading found worth saying (a default file made, or the default Rules used).
  const std::vector<RulesNotice>& notices() const { return notices_; }

  // Step 2. Takes foldaway's own data folder (the database and the lock file) out of the Source folders, whatever name
  // or link the rules file reaches it by: moving the lock file would let a second Run start beside the first. Returns
  // a notice for each Source folder left out. Does nothing for check, which lists every Source folder as written.
  std::vector<RulesNotice> leave_out_own_data_folder(const Filesystem& filesystem);

  // Step 3. Adds the enabled Learned rules after the rules file's Rules, so they lose every tie, with no idle time of
  // their own (the rules file's top-level one applies). Only for run, preview and setup; does nothing for check and
  // fix. Throws DatabaseError if they cannot be read.
  void add_learned_rules(const Record& record);
  // The same, from the raw database: kept only because tests/rules_test.cpp calls it, until ticket 37 may change it.
  void add_learned_rules(Database& database) { add_learned_rules(Record(database)); }

  RulesPurpose purpose() const { return purpose_; }
  const RulesFile& file() const { return file_; }

 private:
  Rules(const std::filesystem::path& home, RulesPurpose purpose) : home_(home), purpose_(purpose) {}

  std::filesystem::path home_;
  RulesPurpose purpose_;
  RulesFile file_;
  std::vector<std::string> problems_;
  std::vector<RulesNotice> notices_;
};

}  // namespace foldaway
