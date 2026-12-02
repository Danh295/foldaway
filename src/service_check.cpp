#include "service_check.hpp"

#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <string>
#include <vector>

extern char** environ;

namespace foldaway {
namespace {

// launchctl answers at once; this only stops a hung one from holding up `status`.
constexpr int kWaitMilliseconds = 3000;

// launchctl's exit status for "Could not find service".
constexpr int kNoSuchService = 113;

// The program to ask. Only in a build with test hooks, FOLDAWAY_TEST_LAUNCHCTL names a stand-in, so the service on the
// machine running the tests never changes what they see. A Release build never reads it.
std::string launchctl_program() {
#ifdef FOLDAWAY_TEST_HOOKS
  if (const char* program = std::getenv("FOLDAWAY_TEST_LAUNCHCTL"); program && *program) return program;
#endif
  return "/bin/launchctl";
}

}  // namespace

ServiceState service_state() {
  posix_spawn_file_actions_t actions;
  if (posix_spawn_file_actions_init(&actions) != 0) return ServiceState::unknown;
  posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
  posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
  posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
  posix_spawnattr_t attributes;
  if (posix_spawnattr_init(&attributes) != 0) {
    posix_spawn_file_actions_destroy(&actions);
    return ServiceState::unknown;
  }
  // Only the three opened above reach launchctl: no other open file of foldaway's (such as the database) does.
  posix_spawnattr_setflags(&attributes, POSIX_SPAWN_CLOEXEC_DEFAULT);
  std::vector<std::string> storage{launchctl_program(), "print",
                                   "gui/" + std::to_string(getuid()) + "/" + kServiceLabel};
  std::vector<char*> argv;
  for (std::string& s : storage) argv.push_back(s.data());
  argv.push_back(nullptr);
  pid_t pid = 0;
  const int spawned = posix_spawn(&pid, argv[0], &actions, &attributes, argv.data(), environ);
  posix_spawnattr_destroy(&attributes);
  posix_spawn_file_actions_destroy(&actions);
  if (spawned != 0) return ServiceState::unknown;

  int status = 0;
  for (int waited = 0;; waited += 20) {
    const pid_t done = waitpid(pid, &status, WNOHANG);
    if (done == pid) break;
    if (done < 0 && errno != EINTR) return ServiceState::unknown;
    if (waited >= kWaitMilliseconds) {
      kill(pid, SIGKILL);
      while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {}
      return ServiceState::unknown;
    }
    const timespec pause{0, 20 * 1000 * 1000};
    nanosleep(&pause, nullptr);
  }
  if (!WIFEXITED(status)) return ServiceState::unknown;
  if (WEXITSTATUS(status) == 0) return ServiceState::loaded;
  if (WEXITSTATUS(status) == kNoSuchService) return ServiceState::not_loaded;
  return ServiceState::unknown;
}

}  // namespace foldaway
