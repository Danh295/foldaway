#pragma once
#include <filesystem>
#include <optional>
#include <utility>

namespace foldaway {

// One file-changing command at a time. Held from before planning until the last Move is recorded, and let go when
// the Lock is destroyed or the program ends in any way (the system drops it with the program's open files), so a
// crashed Run never leaves it stuck.
class Lock {
 public:
  // Takes the lock at path (creating the lock file, never deleting it). Empty if another program holds it. Throws
  // std::system_error if the lock file cannot be opened.
  static std::optional<Lock> try_take(const std::filesystem::path& path);

  Lock(Lock&& other) noexcept : fd_(other.fd_) { other.fd_ = -1; }
  Lock& operator=(Lock&& other) noexcept {
    std::swap(fd_, other.fd_);  // the other one now lets go of whatever this one held
    return *this;
  }
  Lock(const Lock&) = delete;
  Lock& operator=(const Lock&) = delete;
  ~Lock();

 private:
  explicit Lock(int fd) : fd_(fd) {}
  int fd_;
};

}  // namespace foldaway
