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
#include <iterator>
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

// Writes all of text to a pipe. A program that has already ended gives an error (EPIPE, with SIGPIPE ignored so the
// tests themselves are not stopped), not a crash.
void write_all(int fd, std::string_view text) {
  static const bool ignoring = [] { return std::signal(SIGPIPE, SIG_IGN) != SIG_ERR; }();
  (void)ignoring;
  while (!text.empty()) {
    const ssize_t n = write(fd, text.data(), text.size());
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) throw std::system_error(errno, std::generic_category(), "write answers");
    text.remove_prefix(static_cast<std::size_t>(n));
  }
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

std::string Sandbox::launchctl_arguments() const {
  std::ifstream in(tools_ / "launchctl-arguments", std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

Result Sandbox::run(const std::vector<std::string>& args) const {
  return start_process(args, false, nullptr).finish();
}

Result Sandbox::run_with_answers(const std::vector<std::string>& args, const std::string& answers) const {
  return start_process(args, true, &answers).finish();
}

Running Sandbox::start_answering(const std::vector<std::string>& args) const {
  return start_process(args, true, nullptr);
}

Running Sandbox::start_process(const std::vector<std::string>& args, bool answering,
                               const std::string* answers) const {
  int out_pipe[2], err_pipe[2], in_pipe[2];
  if (pipe(out_pipe) != 0 || pipe(err_pipe) != 0 || pipe(in_pipe) != 0) {
    throw std::system_error(errno, std::generic_category(), "pipe");
  }
  // Answers given up front are short, well under a pipe's buffer, so they are written in full before the program
  // starts and the pipe is closed by finish(): the program reads them, then the end of input, and never waits on
  // the test.
  if (answers) {
    try {
      write_all(in_pipe[1], *answers);
    } catch (...) {
      for (int fd : {out_pipe[0], out_pipe[1], err_pipe[0], err_pipe[1], in_pipe[0], in_pipe[1]}) close(fd);
      throw;
    }
  }
  // The test's ends of the pipes must not leak into this or a later child (two commands at once): a child holding
  // another's answer pipe would keep it from ever seeing the end of input.
  for (int fd : {in_pipe[1], out_pipe[0], err_pipe[0]}) fcntl(fd, F_SETFD, FD_CLOEXEC);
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
  if (answering) env_storage.push_back("FOLDAWAY_TEST_ASSUME_TERMINAL=1");
  // The stand-in for launchctl, so the real service on this machine never changes what a test sees.
  // Kept outside the root, so tests that compare the home folder's contents never see it.
  const fs::path launchctl = tools_ / "fake-launchctl";
  std::error_code no_earlier_arguments;  // launchctl_arguments() then reports only this run's
  fs::remove(tools_ / "launchctl-arguments", no_earlier_arguments);
  if (service_exit_) {
    std::ofstream(launchctl, std::ios::binary | std::ios::trunc)
        << "#!/bin/sh\nprintf '%s\\n' \"$@\" > '" << (tools_ / "launchctl-arguments").string() << "'\nexit "
        << *service_exit_ << "\n";
    fs::permissions(launchctl, fs::perms::owner_all);
  } else {
    std::error_code ignored;
    fs::remove(launchctl, ignored);
  }
  env_storage.push_back("FOLDAWAY_TEST_LAUNCHCTL=" + launchctl.string());
  std::vector<char*> envp;
  for (auto& s : env_storage) envp.push_back(s.data());
  envp.push_back(nullptr);

  // fork + chdir + exec rather than posix_spawn: the non-deprecated posix_spawn way to set the working
  // directory only exists on the newest macOS, and CI runners are older.
  pid_t pid = fork();
  if (pid < 0) throw std::system_error(errno, std::generic_category(), "fork");
  if (pid == 0) {
    // Without answers, standard input is /dev/null, so the program never reads the terminal the tests run in.
    const int in = answering ? in_pipe[0] : open("/dev/null", O_RDONLY);
    if (in < 0) _exit(125);
    dup2(in, STDIN_FILENO);
    dup2(out_pipe[1], STDOUT_FILENO);
    dup2(err_pipe[1], STDERR_FILENO);
    for (int fd : {out_pipe[0], out_pipe[1], err_pipe[0], err_pipe[1], in_pipe[0], in_pipe[1]}) close(fd);
    if (in != in_pipe[0]) close(in);
    if (chdir(root_.c_str()) != 0) _exit(126);
    execve(FOLDAWAY_BIN, argv.data(), envp.data());
    _exit(127);
  }
  close(out_pipe[1]);
  close(err_pipe[1]);
  close(in_pipe[0]);

  if (!answering) {
    close(in_pipe[1]);
    in_pipe[1] = -1;
  }
  return Running(pid, in_pipe[1], out_pipe[0], err_pipe[0]);
}

Running::Running(Running&& other) noexcept
    : pid_(other.pid_), in_(other.in_), out_(other.out_), err_(other.err_), result_(std::move(other.result_)) {
  other.pid_ = other.in_ = other.out_ = other.err_ = -1;
}

Running::~Running() {
  if (pid_ < 0) return;
  kill(pid_, SIGKILL);
  for (int fd : {in_, out_, err_}) {
    if (fd >= 0) close(fd);
  }
  int status = 0;
  while (waitpid(pid_, &status, 0) < 0 && errno == EINTR) {}
}

bool Running::read_some(int timeout_ms) {
  std::array<pollfd, 2> fds{{{out_, POLLIN, 0}, {err_, POLLIN, 0}}};
  if (out_ < 0 && err_ < 0) return false;
  const int ready = poll(fds.data(), fds.size(), timeout_ms);
  if (ready < 0 && errno != EINTR) throw std::system_error(errno, std::generic_category(), "poll");
  if (ready <= 0) return true;
  for (size_t i = 0; i < fds.size(); ++i) {
    if (fds[i].fd < 0 || fds[i].revents == 0) continue;  // POLLERR or POLLNVAL too: the read below ends it
    std::array<char, 4096> buffer;
    const ssize_t n = read(fds[i].fd, buffer.data(), buffer.size());
    if (n > 0) {
      (i == 0 ? result_.out : result_.err).append(buffer.data(), static_cast<size_t>(n));
    } else if (n == 0 || errno != EINTR) {
      close(fds[i].fd);
      (i == 0 ? out_ : err_) = -1;
    }
  }
  return out_ >= 0 || err_ >= 0;
}

void Running::wait_for_output(const std::string& text) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
  while (result_.out.find(text) == std::string::npos) {
    if (std::chrono::steady_clock::now() > deadline) {
      throw std::runtime_error("the program never printed \"" + text + "\"; it printed: " + result_.out + result_.err);
    }
    if (!read_some(100)) {
      throw std::runtime_error("the program ended before printing \"" + text + "\"; it printed: " + result_.out +
                               result_.err);
    }
  }
}

void Running::answer(const std::string& line) {
  if (in_ < 0) throw std::logic_error("the program's standard input is closed");
  write_all(in_, line + "\n");
}

Result Running::finish() {
  if (in_ >= 0) {
    close(in_);
    in_ = -1;
  }
  while (read_some(-1)) {}
  int status = 0;
  while (waitpid(pid_, &status, 0) < 0 && errno == EINTR) {}
  pid_ = -1;
  Result result = std::move(result_);
  if (WIFEXITED(status)) result.exit_status = WEXITSTATUS(status);
  else if (WIFSIGNALED(status)) result.exit_status = 128 + WTERMSIG(status);
  return result;
}

}  // namespace harness
