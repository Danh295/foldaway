#include "notify.hpp"

#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <vector>

extern char** environ;

namespace foldaway {
namespace {

// How long osascript may take before it is stopped, so a hung banner never holds up the Run's exit.
constexpr int kWaitMilliseconds = 5000;

// Runs osascript with the text as an argument (never pasted into the script, so no quoting can break it), with no
// input or output, and waits for it a short while.
void show_banner(const std::string& text) {
  posix_spawn_file_actions_t actions;
  if (posix_spawn_file_actions_init(&actions) != 0) return;
  posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
  posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
  posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
  std::vector<std::string> storage{"/usr/bin/osascript",
                                   "-e",
                                   "on run argv",
                                   "-e",
                                   "display notification (item 1 of argv) with title \"foldaway\"",
                                   "-e",
                                   "end run",
                                   text};
  std::vector<char*> argv;
  for (std::string& s : storage) argv.push_back(s.data());
  argv.push_back(nullptr);
  // Only the three opened above reach osascript: no other open file of foldaway's (the database, the lock) does.
  posix_spawnattr_t attributes;
  if (posix_spawnattr_init(&attributes) != 0) {
    posix_spawn_file_actions_destroy(&actions);
    return;
  }
  posix_spawnattr_setflags(&attributes, POSIX_SPAWN_CLOEXEC_DEFAULT);
  pid_t pid = 0;
  const int spawned = posix_spawn(&pid, argv[0], &actions, &attributes, argv.data(), environ);
  posix_spawnattr_destroy(&attributes);
  posix_spawn_file_actions_destroy(&actions);
  if (spawned != 0) return;

  for (int waited = 0; waited < kWaitMilliseconds; waited += 20) {
    const pid_t done = waitpid(pid, nullptr, WNOHANG);
    if (done == pid || (done < 0 && errno != EINTR)) return;
    const timespec pause{0, 20 * 1000 * 1000};
    nanosleep(&pause, nullptr);
  }
  kill(pid, SIGKILL);
  while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {}
}

}  // namespace

std::string moved_notification_text(std::size_t moved, bool receipt_saved) {
  std::string text = "Moved " + std::to_string(moved) + (moved == 1 ? " file." : " files.");
  if (receipt_saved) {
    text += std::string(" Run \"foldaway log\" to see ") + (moved == 1 ? "it." : "them.");
  } else {
    text += " Its record could not be saved; run \"foldaway run\" in a terminal to see why.";
  }
  return text;
}

void notify_moved(std::size_t moved, bool receipt_saved) noexcept {
  try {
    const std::string text = moved_notification_text(moved, receipt_saved);
#ifdef FOLDAWAY_TEST_HOOKS
    if (const char* file = std::getenv("FOLDAWAY_TEST_NOTIFY_FILE"); file && *file) {
      std::ofstream(file, std::ios::app) << "foldaway: " << text << "\n";
      return;
    }
#endif
    show_banner(text);
  } catch (...) {
    // Best effort: a notification that cannot be shown changes nothing.
  }
}

}  // namespace foldaway
