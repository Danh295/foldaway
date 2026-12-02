#include "filesystem.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <CoreServices/CoreServices.h>
#include <sys/attr.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstddef>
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
      const int error = errno;
      if (error == ENOENT) continue;  // vanished while listing
      struct stat folder_info {};
      if ((error == EACCES || error == EPERM) && ::fstatat(fd, ".", &folder_info, 0) != 0) {
        // Looking at "." inside the folder also fails, so the folder has no search permission: none of its files
        // can be looked at, and it is reported as unreadable rather than shown with files silently missing.
        listing.error = std::error_code(error, std::generic_category());
        break;
      }
      // Anything else (a disk error, or an access rule on this one file) is about this file: it is listed with its
      // error, to be reported and skipped while the rest of the folder carries on.
      FolderEntry broken;
      broken.name = name;
      broken.error = std::error_code(error, std::generic_category());
      listing.entries.push_back(std::move(broken));
      continue;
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
  if (::lstat(path.c_str(), &info) == 0) return true;
  // Something is there that may not be looked at (an access rule on that one file): taken, never assumed free. The
  // folder itself being shut is caught before names are chosen (destination_error), so this cannot hold for every
  // name in it. Any other error (not there, a name too long) is not something in the way.
  return errno == EACCES || errno == EPERM;
}

std::optional<std::uint64_t> RealFilesystem::disk_of(const std::filesystem::path& path) const {
  std::filesystem::path at = path.lexically_normal();
  if (!at.has_filename() && at.has_relative_path()) at = at.parent_path();  // drop a trailing "/"
  bool walked_up = false;
  while (true) {
    struct stat info {};
    if (::stat(at.c_str(), &info) == 0) {
      // A missing path directly under /Volumes is a drive that is not plugged in, not a folder on the boot disk.
      // (Compared without letter case, as the boot disk ignores it: "/volumes/Backup" is the same place; and with
      // links followed, so "~/Drives" linking to /Volumes is caught too.)
      if (walked_up) {
        char real[PATH_MAX];
        const bool volumes = ::strcasecmp(at.c_str(), "/Volumes") == 0 ||
                             (::realpath(at.c_str(), real) && ::strcasecmp(real, "/Volumes") == 0);
        if (volumes) return std::nullopt;
      }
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

std::filesystem::path RealFilesystem::resolved_path(const std::filesystem::path& path) const {
  std::error_code error;
  std::filesystem::path resolved = std::filesystem::weakly_canonical(path, error);
  return error ? path : resolved;
}

std::error_code RealFilesystem::create_folders(const std::filesystem::path& folder,
                                               std::vector<std::filesystem::path>& made) {
  // One mkdir per level, from the top down: mkdir itself says whether it made the folder (success) or found
  // something already there (EEXIST), so a folder another program made at the same moment is never counted as ours.
  std::filesystem::path at;
  for (const std::filesystem::path& part : folder.lexically_normal()) {
    if (part.empty()) continue;  // the empty name after a trailing "/"
    at /= part;
    if (::mkdir(at.c_str(), 0755) == 0) {
      made.push_back(at);
      continue;
    }
    const int error = errno;
    struct stat info {};
    // Something already there is fine only if it is a folder (or a link to one).
    if (error == EEXIST && ::stat(at.c_str(), &info) == 0 && S_ISDIR(info.st_mode)) continue;
    if (error == EEXIST) return std::make_error_code(std::errc::not_a_directory);
    // An existing folder above that we may not write to (such as "/" or "/Users") also refuses mkdir; it is fine
    // as long as it is a folder.
    if ((error == EACCES || error == EPERM || error == EROFS || error == EISDIR) && ::stat(at.c_str(), &info) == 0 &&
        S_ISDIR(info.st_mode)) {
      continue;
    }
    return std::error_code(error, std::generic_category());
  }
  return {};
}

std::error_code RealFilesystem::rename_exclusive(const std::filesystem::path& from, const std::filesystem::path& to) {
  // RENAME_EXCL makes the kernel refuse when anything is at the target, in one step, so no check-then-rename gap
  // lets a file arriving in between be replaced.
  if (::renamex_np(from.c_str(), to.c_str(), RENAME_EXCL) != 0) return std::error_code(errno, std::generic_category());
  return {};
}

std::error_code RealFilesystem::destination_error(const std::filesystem::path& path) const {
  std::filesystem::path at = path.lexically_normal();
  if (!at.has_filename() && at.has_relative_path()) at = at.parent_path();  // drop a trailing "/"
  while (true) {
    struct stat info {};
    if (::stat(at.c_str(), &info) == 0) {
      if (!S_ISDIR(info.st_mode)) return {};  // a file in the way: blocked_by_file says so
      // Looking inside: "folder/." can be looked at only with search permission on the folder, the same
      // permission that seeing whether a name in it is taken needs.
      if (::stat((at / ".").c_str(), &info) != 0) return std::error_code(errno, std::generic_category());
      return {};
    }
    const int error = errno;
    // Not there yet (or a file above it): look further up, as blocked_by_file does.
    if (error != ENOENT && error != ENOTDIR) return std::error_code(error, std::generic_category());
    if (error == ENOENT && ::lstat(at.c_str(), &info) == 0) return {};  // a link to nothing: the disk check's case
    if (!at.has_relative_path()) return {};
    at = at.parent_path();
  }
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

namespace foldaway {
namespace {

// Dates are kept within about 300 years of 1970, so turning them into the clock's microseconds (and adding an idle
// time later) cannot overflow, whatever a disk or Spotlight reports.
constexpr std::int64_t kMaxSecondsFrom1970 = 10'000'000'000;

std::chrono::system_clock::time_point from_seconds(std::int64_t seconds, std::int64_t microseconds) {
  const std::int64_t clamped = std::clamp(seconds, -kMaxSecondsFrom1970, kMaxSecondsFrom1970);
  return std::chrono::system_clock::time_point(std::chrono::seconds(clamped) + std::chrono::microseconds(microseconds));
}

std::chrono::system_clock::time_point to_time_point(const timespec& t) {
  return from_seconds(t.tv_sec, t.tv_nsec / 1000);
}

// When the file arrived in its folder, from the file system's date-added attribute (kept by cp -p and mv, unlike
// the modified date). Empty if the disk does not record it. Sets failed when the file could not be looked at
// (it vanished, or no permission), which is not the same as a disk that keeps no such date.
std::optional<std::chrono::system_clock::time_point> added_time(const std::filesystem::path& path, bool& failed) {
  attrlist request{};
  request.bitmapcount = ATTR_BIT_MAP_COUNT;
  request.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_ADDEDTIME;
  struct __attribute__((aligned(4), packed)) {
    std::uint32_t length;
    attribute_set_t returned;
    timespec added;
  } reply{};
  if (::getattrlist(path.c_str(), &request, &reply, sizeof reply, FSOPT_NOFOLLOW) != 0) {
    failed = errno != ENOTSUP && errno != EINVAL;  // those two mean the disk does not offer the attribute
    return std::nullopt;
  }
  if (!(reply.returned.commonattr & ATTR_CMN_ADDEDTIME)) return std::nullopt;
  timespec added;  // copied out, because inside the packed reply it may not be aligned for a timespec
  std::memcpy(&added, reinterpret_cast<const char*>(&reply) + offsetof(decltype(reply), added), sizeof added);
  return to_time_point(added);
}

// A Spotlight date attribute of an item, if it has one.
std::optional<std::chrono::system_clock::time_point> spotlight_date(MDItemRef item, CFStringRef name) {
  CFTypeRef value = MDItemCopyAttribute(item, name);
  if (!value) return std::nullopt;
  std::optional<std::chrono::system_clock::time_point> result;
  if (CFGetTypeID(value) == CFDateGetTypeID()) {
    const double since_1970 = CFDateGetAbsoluteTime(static_cast<CFDateRef>(value)) + kCFAbsoluteTimeIntervalSince1970;
    if (std::isfinite(since_1970)) {
      const double clamped = std::clamp(since_1970, -static_cast<double>(kMaxSecondsFrom1970),
                                        static_cast<double>(kMaxSecondsFrom1970));
      const double whole = std::floor(clamped);
      result = from_seconds(static_cast<std::int64_t>(whole), static_cast<std::int64_t>((clamped - whole) * 1e6));
    }
  }
  CFRelease(value);
  return result;
}

// When the file was last opened, from Spotlight. Empty when Spotlight has no record. For a file it has no record
// of, Spotlight answers with the modified date it last saw instead (seen on macOS 26), which may be newer than the
// file's current one; a last-used date equal to Spotlight's own modified date is therefore not counted as an open.
std::optional<std::chrono::system_clock::time_point> last_opened_time(const std::filesystem::path& path) {
  CFStringRef cf_path = CFStringCreateWithFileSystemRepresentation(nullptr, path.c_str());
  if (!cf_path) return std::nullopt;
  MDItemRef item = MDItemCreate(nullptr, cf_path);
  CFRelease(cf_path);
  if (!item) return std::nullopt;
  std::optional<std::chrono::system_clock::time_point> result = spotlight_date(item, kMDItemLastUsedDate);
  if (result && (result == spotlight_date(item, kMDItemContentModificationDate) ||
                 result == spotlight_date(item, kMDItemFSContentChangeDate))) {
    result.reset();
  }
  CFRelease(item);
  return result;
}

}  // namespace

std::chrono::system_clock::time_point added_date(std::optional<std::chrono::system_clock::time_point> recorded,
                                                 std::chrono::system_clock::time_point status_changed) {
  return recorded.value_or(status_changed);
}

std::optional<FileDates> RealFilesystem::file_dates(const std::filesystem::path& path) const {
  struct stat info {};
  if (::lstat(path.c_str(), &info) != 0) return std::nullopt;
  FileDates dates;
  dates.modified = to_time_point(info.st_mtimespec);
  bool failed = false;
  const std::optional<std::chrono::system_clock::time_point> recorded = added_time(path, failed);
  if (failed) return std::nullopt;
  dates.added = added_date(recorded, to_time_point(info.st_ctimespec));
  dates.last_opened = last_opened_time(path);
  return dates;
}

}  // namespace foldaway
