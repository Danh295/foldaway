// The test harness. Tests run the real `foldaway` binary as a separate process.
//
// - A Sandbox gives each test a fresh temp folder with an empty Downloads folder. The program runs with that folder as
//   its working directory and HOME, so `~/Downloads` is the sandbox's Downloads, the rules file is rules_path(), and
//   the database and lock file under `~/Library/Application Support/Foldaway/` are database_path() and lock_path().
//   HOME is the only way the program is told them. Read the database with `tests/db_reader.hpp`.
// - Test hooks (read only in FOLDAWAY_TEST_HOOKS builds): the harness sets FOLDAWAY_TEST_SETTLE_SECONDS=0 so the
//   readiness check's 3-second wait is skipped; set_settle_seconds() restores a real wait for one test.
// - Crash points: stop_before_rename(), stop_after_rename() and alter_before_rename() steer the fault-injecting
//   Filesystem (`src/fault_filesystem.hpp`) that `run`, `undo` and `fix` use; deny_folder_access() makes it answer
//   EPERM for one folder, as macOS does for a reset privacy grant (chmod cannot make EPERM); clear_faults() turns
//   them all off.
// - Prompts: run() gives the program /dev/null as standard input (not a terminal), so a command that asks (`start`,
//   `run --backlog`, `fix`) refuses instead of waiting and no test hangs. run_with_answers() pipes answer lines in
//   and sets FOLDAWAY_TEST_ASSUME_TERMINAL=1, so the program treats the pipe (and its standard error) as a terminal,
//   as `input_is_terminal()` and `error_is_terminal()` (`src/prompt.hpp`) would for a real one.
// - Two commands at once: start_answering() starts the program with its standard input left open and returns a
//   Running, so a test can wait for a question, run another command meanwhile, then answer.
#pragma once
#include <chrono>
#include <filesystem>
#include <map>
#include <stdexcept>
#include <optional>
#include <string>
#include <vector>

namespace harness {

struct Result {
  int exit_status = -1;  // process exit code, or 128 + signal number if it was killed
  std::string out;
  std::string err;
};

// A program still running, started by Sandbox::start_answering. Its standard input is a pipe that stays open, so a
// test can wait for a question, do something else (such as run a second command), and only then answer. Every wait has
// a deadline, so a test fails instead of hanging. Destroying it before finish() kills the program.
class Running {
 public:
  Running(Running&& other) noexcept;
  Running& operator=(Running&&) = delete;
  Running(const Running&) = delete;
  ~Running();

  // Reads what the program prints until its standard output holds text. Throws if the program ends, or 30 seconds
  // pass, first.
  void wait_for_output(const std::string& text);
  // Writes one answer line to the program.
  void answer(const std::string& line);
  // Closes the program's standard input (a missing answer then reads as the end of input), waits for it to end and
  // returns everything it printed.
  Result finish();

 private:
  friend class Sandbox;
  Running(int pid, int in, int out, int err) : pid_(pid), in_(in), out_(out), err_(err) {}
  // Waits up to timeout_ms for output and reads what is there; false once both outputs have closed.
  bool read_some(int timeout_ms);

  int pid_ = -1;
  int in_ = -1, out_ = -1, err_ = -1;
  Result result_;
};

// Sets a file's modified date and, if given, its date-added (the date the file system records when a file arrives in
// a folder; foldaway counts idle time from it). Throws if the file system refuses.
void set_file_dates(const std::filesystem::path& file, std::chrono::system_clock::time_point modified,
                    std::optional<std::chrono::system_clock::time_point> added = std::nullopt);

// A throwaway world for one test: an empty Downloads folder and a database location that does
// not exist yet, both inside a fresh temporary directory that is removed when the Sandbox is destroyed. The program
// finds the database (and its lock file) under its HOME, which the Sandbox sets to root(), so it is told these
// paths through HOME alone: no other setting is needed, and the shipped program reads none.
class Sandbox {
 public:
  Sandbox();
  // A sandbox whose home folder (the root) has this name, inside a fresh temp folder: for a home folder whose path
  // holds characters that must be escaped when printed.
  explicit Sandbox(const std::string& home_name);
  ~Sandbox();
  Sandbox(const Sandbox&) = delete;
  Sandbox& operator=(const Sandbox&) = delete;

  const std::filesystem::path& root() const { return root_; }
  std::filesystem::path downloads() const { return root_ / "Downloads"; }
  // ~/Library/Application Support/Foldaway/, as the program derives it from HOME.
  std::filesystem::path data_folder() const { return root_ / "Library" / "Application Support" / "Foldaway"; }
  std::filesystem::path database_path() const { return data_folder() / "foldaway.db"; }
  std::filesystem::path lock_path() const { return data_folder() / "foldaway.lock"; }
  // The program runs with HOME set to the sandbox root, so "~/Downloads" is downloads() and the rules file
  // lives at rules_path(). The real home folder is never reachable through the program's own paths.
  const std::filesystem::path& home() const { return root_; }
  std::filesystem::path rules_path() const { return root_ / ".config" / "foldaway" / "rules.toml"; }
  // Where the program writes its notification instead of showing a banner (through FOLDAWAY_TEST_NOTIFY_FILE, set
  // for every run), so no test shows a real banner. Missing until a Run notifies.
  std::filesystem::path notification_path() const { return root_ / "notification.txt"; }
  // Writes the rules file (creating its folders) so a test can start from a chosen file.
  void write_rules(const std::string& text) const;

  // Runs the foldaway program as a separate process with the sandbox root as its working directory
  // and as its HOME. Its standard input is /dev/null, which is not a terminal, so a command that asks a question
  // refuses instead of waiting for an answer.
  Result run(const std::vector<std::string>& args) const;

  // As run, but the program's standard input is a pipe holding the answers (closed after them, so a missing answer
  // reads as the end of input, never a wait), and the program treats it as a terminal through
  // FOLDAWAY_TEST_ASSUME_TERMINAL, a test-build hook, so it asks its questions. Each answer is one line.
  Result run_with_answers(const std::vector<std::string>& args, const std::string& answers) const;

  // As run_with_answers, but the program is left running with its standard input open: the test answers through the
  // Running it returns, when it chooses.
  Running start_answering(const std::vector<std::string>& args) const;

  // The readiness check's wait for the program, through FOLDAWAY_TEST_SETTLE_SECONDS. 0 by default so tests do not
  // spend seconds on each call; a test of the wait itself sets it.
  // 0 to 60: the program ignores anything else and waits its usual 3 seconds.
  void set_settle_seconds(int seconds) {
    if (seconds < 0 || seconds > 60) throw std::invalid_argument("set_settle_seconds takes 0 to 60");
    settle_seconds_ = seconds;
  }

  // Faults for the program's test-build Filesystem (ticket 10), which counts rename attempts from 1 (a Move whose
  // name is free makes one; each "name (N)" tried makes another; undo makes one per file). The program is killed
  // (SIGKILL, so the exit status is 137) just before or just after the Nth rename attempt; alter_before_rename
  // appends "!" to the file being renamed just before the Nth attempt, after the Mover's last check. They hold for
  // every later run() until clear_faults().
  void stop_before_rename(int n) { faults_["FOLDAWAY_TEST_STOP_BEFORE_RENAME"] = std::to_string(n); }
  void stop_after_rename(int n) { faults_["FOLDAWAY_TEST_STOP_AFTER_RENAME"] = std::to_string(n); }
  void alter_before_rename(int n) { faults_["FOLDAWAY_TEST_ALTER_BEFORE_RENAME"] = std::to_string(n); }
  // Listing this exact folder fails with EPERM, as macOS answers for a folder whose privacy grant (such as Downloads)
  // was reset or denied, which chmod cannot make (ticket 16).
  void deny_folder_access(const std::filesystem::path& folder) {
    faults_["FOLDAWAY_TEST_DENY_FOLDER"] = folder.string();
  }
  void clear_faults() { faults_.clear(); }

  // What `status` learns about the background service (ticket 12). The program runs a stand-in for launchctl
  // (through FOLDAWAY_TEST_LAUNCHCTL) that exits with this code: 0 as for a loaded service, 113 (the default) as for
  // one launchd does not know. Without a code, the stand-in cannot be started at all.
  void set_service_exit(std::optional<int> code) { service_exit_ = code; }
  // The arguments the launchctl stand-in was started with during the last run, one per line ("" if it was not).
  std::string launchctl_arguments() const;

 private:
  std::filesystem::path root_;
  std::filesystem::path removed_;  // what the destructor removes: root_, or the temp folder holding it
  int settle_seconds_ = 0;
  std::map<std::string, std::string> faults_;  // environment variables for the program's test-build Filesystem
  std::optional<int> service_exit_ = 113;
  std::filesystem::path tools_;  // a temp folder of its own for the launchctl stand-in, removed with the Sandbox

  // Starts the program; with answering, its standard input is a pipe the Running writes to and the program treats
  // as a terminal, otherwise /dev/null.
  // answers, if given, are written to it before the program starts.
  Running start_process(const std::vector<std::string>& args, bool answering, const std::string* answers) const;
};

}  // namespace harness
