#include "harness.hpp"

#include <fcntl.h>
#include <poll.h>
#include <sys/attr.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <csignal>
#include <fstream>
#include <cerrno>
#include <cstdlib>
#include <stdexcept>
#include <string_view>
#include <system_error>

extern char** environ;

namespace harness {
namespace fs = std::filesystem;

namespace {
timespec to_timespec(std::chrono::system_clock::time_point t) {
  // Whole seconds rounded down, so the nanoseconds part is never negative, even before 1970.
  const auto whole = std::chrono::floor<std::chrono::seconds>(t.time_since_epoch());
  const auto rest = std::chrono::duration_cast<std::chrono::nanoseconds>(t.time_since_epoch() - whole);
  return {static_cast<time_t>(whole.count()), static_cast<long>(rest.count())};
}
}  // namespace

void set_file_dates(const fs::path& file, std::chrono::system_clock::time_point modified,
                    std::optional<std::chrono::system_clock::time_point> added) {
  const timespec times[2] = {to_timespec(modified), to_timespec(modified)};  // accessed, modified
  if (utimensat(AT_FDCWD, file.c_str(), times, AT_SYMLINK_NOFOLLOW) != 0) {
    throw std::system_error(errno, std::generic_category(), "utimensat " + file.string());
  }
  if (!added) return;
  attrlist request{};
  request.bitmapcount = ATTR_BIT_MAP_COUNT;
  request.commonattr = ATTR_CMN_ADDEDTIME;
  timespec value = to_timespec(*added);
  if (setattrlist(file.c_str(), &request, &value, sizeof value, FSOPT_NOFOLLOW) != 0) {
    throw std::system_error(errno, std::generic_category(), "setattrlist " + file.string());
  }
}

Sandbox::Sandbox() {
  std::string pattern = (fs::temp_directory_path() / "foldaway-test-XXXXXX").string();
  if (!mkdtemp(pattern.data())) throw std::system_error(errno, std::generic_category(), "mkdtemp");
  root_ = fs::canonical(pattern);
  removed_ = root_;
  fs::create_directory(downloads());
  std::string tools = (fs::temp_directory_path() / "foldaway-test-tools-XXXXXX").string();
  if (!mkdtemp(tools.data())) throw std::system_error(errno, std::generic_category(), "mkdtemp");
  tools_ = tools;
}

Sandbox::Sandbox(const std::string& home_name) : Sandbox() {
  removed_ = root_;
  root_ = root_ / home_name;
  fs::create_directories(downloads());
}

Sandbox::~Sandbox() {
  std::error_code ignored;
  fs::remove_all(removed_, ignored);
  fs::remove_all(tools_, ignored);
}

void Sandbox::write_rules(const std::string& text) const {
  fs::create_directories(rules_path().parent_path());
  std::ofstream(rules_path(), std::ios::binary) << text;
}

Result Sandbox::run(const std::vector<std::string>& args) const { return run_process(args, std::nullopt); }

Result Sandbox::run_with_answers(const std::vector<std::string>& args, const std::string& answers) const {
  return run_process(args, answers);
}

Result Sandbox::run_process(const std::vector<std::string>& args, const std::optional<std::string>& answers) const {
  int out_pipe[2], err_pipe[2], in_pipe[2] = {-1, -1};
  if (pipe(out_pipe) != 0 || pipe(err_pipe) != 0) throw std::system_error(errno, std::generic_category(), "pipe");
  if (answers && pipe(in_pipe) != 0) throw std::system_error(errno, std::generic_category(), "pipe");
  const int null_in = answers ? -1 : open("/dev/null", O_RDONLY);
  if (!answers && null_in < 0) throw std::system_error(errno, std::generic_category(), "open /dev/null");

  std::vector<std::string> storage{FOLDAWAY_BIN};
  storage.insert(storage.end(), args.begin(), args.end());
  std::vector<char*> argv;
  for (auto& s : storage) argv.push_back(s.data());
  argv.push_back(nullptr);

  // The child gets a copy of our environment with HOME replaced by the sandbox, the readiness wait set
  // (see set_settle_seconds), the notification sent to a file (see notification_path) and any faults (see
  // stop_before_rename), built before fork.
  std::vector<std::string> env_storage;
  for (char** e = environ; *e; ++e) {
    if (std::string_view(*e).starts_with("HOME=")) continue;
    if (std::string_view(*e).starts_with("FOLDAWAY_TEST_")) continue;  // only the ones set below reach the program
    env_storage.emplace_back(*e);
  }
  env_storage.push_back("HOME=" + root_.string());
  env_storage.push_back("FOLDAWAY_TEST_SETTLE_SECONDS=" + std::to_string(settle_seconds_));
  env_storage.push_back("FOLDAWAY_TEST_NOTIFY_FILE=" + notification_path().string());
  for (const auto& [name, value] : faults_) env_storage.push_back(name + "=" + value);
  // The stand-in for launchctl, so the real service on this machine never changes what a test sees.
  // Kept outside the root, so tests that compare the home folder's contents never see it.
  const fs::path launchctl = tools_ / "fake-launchctl";
  if (service_exit_) {
    std::ofstream(launchctl, std::ios::binary | std::ios::trunc) << "#!/bin/sh\nexit " << *service_exit_ << "\n";
    fs::permissions(launchctl, fs::perms::owner_all);
  } else {
    std::error_code ignored;
    fs::remove(launchctl, ignored);
  }
  env_storage.push_back("FOLDAWAY_TEST_LAUNCHCTL=" + launchctl.string());
  if (answers) env_storage.push_back("FOLDAWAY_TEST_ASSUME_TERMINAL=1");
  std::vector<char*> envp;
  for (auto& s : env_storage) envp.push_back(s.data());
  envp.push_back(nullptr);

  // fork + chdir + exec rather than posix_spawn: the non-deprecated posix_spawn way to set the working
  // directory only exists on the newest macOS, and CI runners are older.
  pid_t pid = fork();
  if (pid < 0) throw std::system_error(errno, std::generic_category(), "fork");
  if (pid == 0) {
    dup2(answers ? in_pipe[0] : null_in, STDIN_FILENO);
    dup2(out_pipe[1], STDOUT_FILENO);
    dup2(err_pipe[1], STDERR_FILENO);
    for (int fd : {out_pipe[0], out_pipe[1], err_pipe[0], err_pipe[1], in_pipe[0], in_pipe[1], null_in}) {
      if (fd >= 0) close(fd);
    }
    if (chdir(root_.c_str()) != 0) _exit(126);
    signal(SIGPIPE, SIG_DFL);  // an ignored signal stays ignored across exec; the program gets the usual one
    execve(FOLDAWAY_BIN, argv.data(), envp.data());
    _exit(127);
  }
  close(out_pipe[1]);
  close(err_pipe[1]);
  if (null_in >= 0) close(null_in);
  if (answers) {
    // All the answers are written and the pipe closed before any output is read: they are a few bytes, well within
    // a pipe's buffer, so this never waits on the program, which then reads them and meets end of input.
    close(in_pipe[0]);
    // A program that exits without reading must give this write an error, not stop the tests with SIGPIPE.
    signal(SIGPIPE, SIG_IGN);
    std::string_view rest(*answers);
    while (!rest.empty()) {
      const ssize_t n = write(in_pipe[1], rest.data(), rest.size());
      if (n < 0 && errno == EINTR) continue;
      if (n <= 0) break;  // the program stopped reading (it exited): what it did not read is not an answer
      rest.remove_prefix(static_cast<std::size_t>(n));
    }
    close(in_pipe[1]);
  }

  Result result;
  std::array<pollfd, 2> fds{{{out_pipe[0], POLLIN, 0}, {err_pipe[0], POLLIN, 0}}};
  int open_count = 2;
  while (open_count > 0) {
    if (poll(fds.data(), fds.size(), -1) < 0 && errno != EINTR) break;
    for (size_t i = 0; i < fds.size(); ++i) {
      if (fds[i].fd < 0 || !(fds[i].revents & (POLLIN | POLLHUP))) continue;
      std::array<char, 4096> buffer;
      ssize_t n = read(fds[i].fd, buffer.data(), buffer.size());
      if (n > 0) {
        (i == 0 ? result.out : result.err).append(buffer.data(), static_cast<size_t>(n));
      } else {
        close(fds[i].fd);
        fds[i].fd = -1;
        --open_count;
      }
    }
  }

  int status = 0;
  while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
  if (WIFEXITED(status)) result.exit_status = WEXITSTATUS(status);
  else if (WIFSIGNALED(status)) result.exit_status = 128 + WTERMSIG(status);
  return result;
}

}  // namespace harness
