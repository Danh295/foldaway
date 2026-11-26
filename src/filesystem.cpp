#include "filesystem.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>

#include <cerrno>
#include <cstring>
#include <strings.h>

namespace foldaway {

FolderListing RealFilesystem::list_folder(const std::filesystem::path& folder) const {
  FolderListing listing;
  DIR* dir = ::opendir(folder.c_str());
  if (!dir) {
    listing.error = std::error_code(errno, std::generic_category());
    return listing;
  }
  const int fd = ::dirfd(dir);
  while (true) {
    // readdir returns null both at the end and on an error; only errno tells them apart, so it is cleared right
    // before each call (fstatat below may have left it set).
    errno = 0;
    const dirent* item = ::readdir(dir);
    if (!item) break;
    const char* name = item->d_name;
    if (std::strcmp(name, ".") == 0 || std::strcmp(name, "..") == 0) continue;
    struct stat info {};
    if (::fstatat(fd, name, &info, AT_SYMLINK_NOFOLLOW) != 0) {
      if (errno == ENOENT) continue;  // vanished while listing
      // Any other failure (no search permission on the folder, a disk error) means the folder's files cannot be
      // looked at, so the folder is reported as unreadable rather than shown with files silently missing.
      listing.error = std::error_code(errno, std::generic_category());
      break;
    }
    FolderEntry entry;
    entry.name = name;
    if (S_ISREG(info.st_mode)) entry.kind = EntryKind::regular_file;
    else if (S_ISDIR(info.st_mode)) entry.kind = EntryKind::directory;
    else if (S_ISLNK(info.st_mode)) entry.kind = EntryKind::symbolic_link;
    else entry.kind = EntryKind::other;
    entry.size_bytes = info.st_size > 0 ? static_cast<std::uint64_t>(info.st_size) : 0;
    listing.entries.push_back(std::move(entry));
  }
  if (const int read_error = errno; !listing.error && read_error != 0) {
    listing.error = std::error_code(read_error, std::generic_category());
  }
  if (listing.error) listing.entries.clear();
  ::closedir(dir);
  return listing;
}

bool RealFilesystem::exists(const std::filesystem::path& path) const {
  struct stat info {};
  return ::lstat(path.c_str(), &info) == 0;
}

std::optional<std::uint64_t> RealFilesystem::disk_of(const std::filesystem::path& path) const {
  std::filesystem::path at = path.lexically_normal();
  if (!at.has_filename() && at.has_relative_path()) at = at.parent_path();  // drop a trailing "/"
  bool walked_up = false;
  while (true) {
    struct stat info {};
    if (::stat(at.c_str(), &info) == 0) {
      // A missing path directly under /Volumes is a drive that is not plugged in, not a folder on the boot disk.
      // (Compared without letter case, as the boot disk ignores it: "/volumes/Backup" is the same place.)
      if (walked_up && ::strcasecmp(at.c_str(), "/Volumes") == 0) return std::nullopt;
      return static_cast<std::uint64_t>(info.st_dev);
    }
    // Walk up only past a path that is simply not there yet. Any other error, or a symbolic link whose target is
    // missing (it may point at another disk), leaves the disk unknown.
    if (errno != ENOENT) return std::nullopt;
    if (::lstat(at.c_str(), &info) == 0) return std::nullopt;
    if (!at.has_relative_path()) return std::nullopt;  // even the root could not be read
    at = at.parent_path();
    walked_up = true;
  }
}

std::optional<FolderIdentity> RealFilesystem::folder_identity(const std::filesystem::path& path) const {
  struct stat info {};
  if (::stat(path.c_str(), &info) != 0 || !S_ISDIR(info.st_mode)) return std::nullopt;
  return FolderIdentity{static_cast<std::uint64_t>(info.st_dev), static_cast<std::uint64_t>(info.st_ino)};
}

std::optional<FileState> RealFilesystem::file_state(const std::filesystem::path& path) const {
  struct stat info {};
  if (::lstat(path.c_str(), &info) != 0 || !S_ISREG(info.st_mode)) return std::nullopt;
  FileState state;
  state.size_bytes = info.st_size > 0 ? static_cast<std::uint64_t>(info.st_size) : 0;
  state.modified_seconds = info.st_mtimespec.tv_sec;
  state.modified_nanoseconds = info.st_mtimespec.tv_nsec;
  state.disk = static_cast<std::uint64_t>(info.st_dev);
  state.inode = static_cast<std::uint64_t>(info.st_ino);
  return state;
}

bool RealFilesystem::blocked_by_file(const std::filesystem::path& path) const {
  std::filesystem::path at = path.lexically_normal();
  if (!at.has_filename() && at.has_relative_path()) at = at.parent_path();  // drop a trailing "/"
  while (true) {
    struct stat info {};
    if (::stat(at.c_str(), &info) == 0) return !S_ISDIR(info.st_mode);
    // ENOENT: not there yet; ENOTDIR: something above is not a folder. Either way, look further up. Any other
    // error (or a broken link) says nothing about a file in the way; the disk check deals with those.
    const int error = errno;
    if (error != ENOENT && error != ENOTDIR) return false;
    if (error == ENOENT && ::lstat(at.c_str(), &info) == 0) return false;
    if (!at.has_relative_path()) return false;
    at = at.parent_path();
  }
}

}  // namespace foldaway
