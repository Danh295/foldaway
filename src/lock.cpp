#include "lock.hpp"

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

#include <cerrno>
#include <system_error>

namespace foldaway {

std::optional<Lock> Lock::try_take(const std::filesystem::path& path) {
  // O_CLOEXEC: a program foldaway starts (such as a notification helper) must not inherit, and so keep, the lock.
  // O_NOFOLLOW: a link put in its place is refused, never followed to make or lock a file somewhere else.
  const int fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0644);
  if (fd < 0) throw std::system_error(errno, std::generic_category(), "cannot open the lock file " + path.string());
  // flock, not a lock on a byte range: it belongs to this open file, so nothing else in the program can drop it by
  // closing another handle to the same file.
  while (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
    if (errno == EINTR) continue;
    const int error = errno;
    ::close(fd);
    if (error == EWOULDBLOCK) return std::nullopt;
    throw std::system_error(error, std::generic_category(), "cannot lock " + path.string());
  }
  return Lock(fd);
}

Lock::~Lock() {
  if (fd_ >= 0) ::close(fd_);  // closing lets go of the lock
}

}  // namespace foldaway
