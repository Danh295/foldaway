#pragma once
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

namespace foldaway {

// What kind of thing a folder entry is, seen without following symbolic links.
enum class EntryKind { regular_file, directory, symbolic_link, other };

struct FolderEntry {
  std::string name;  // the entry's name inside its folder
  EntryKind kind = EntryKind::other;
  std::uint64_t size_bytes = 0;
  // Set when this one entry could not be looked at (a disk error, say) although the folder itself could; kind and
  // size are then unknown. One such file is reported and skipped, not a reason to call the whole folder unreadable.
  std::error_code error{};
};

struct FolderListing {
  std::vector<FolderEntry> entries;  // in no particular order
  std::error_code error;             // set when the folder itself could not be read; entries is then empty
};

struct FolderIdentity {
  std::uint64_t disk = 0;
  std::uint64_t inode = 0;
  auto operator<=>(const FolderIdentity&) const = default;
};

// What the readiness check compares between two looks at a plain file: a download still being written changes its
// size or modified time, and a file replaced by another under the same name changes its disk or inode (together,
// the glossary's File identity).
struct FileState {
  std::uint64_t size_bytes = 0;
  // The modified time as the disk gives it, seconds and nanoseconds since 1970 kept apart: joining them into one
  // number can overflow for the earliest dates a disk can hold.
  std::int64_t modified_seconds = 0;
  std::int64_t modified_nanoseconds = 0;
  std::uint64_t disk = 0;
  std::uint64_t inode = 0;
  bool operator==(const FileState&) const = default;
};

// The same file: the same disk and inode. Size and modified time are not compared, so a file the user edited after
// foldaway moved it still counts as the one foldaway moved. False when a (the file looked for) is not there.
inline bool same_file(const std::optional<FileState>& a, const FileState& b) {
  return a && a->disk == b.disk && a->inode == b.inode;
}

// The dates that decide whether a file is idle.
struct FileDates {
  std::optional<std::chrono::system_clock::time_point> added;        // when it arrived in its folder, if known
  std::chrono::system_clock::time_point modified;                    // when its contents last changed
  std::optional<std::chrono::system_clock::time_point> last_opened;  // only when macOS recorded an open
};

// The added date to use: the one the disk recorded, or, on a disk that records none (exFAT, a network share), the
// file's status-change time, which a copy or move into the folder sets to the arrival time even when it keeps the
// old modified date.
std::chrono::system_clock::time_point added_date(std::optional<std::chrono::system_clock::time_point> recorded,
                                                 std::chrono::system_clock::time_point status_changed);

// The seam between foldaway and the disk. The Planner only reads through it, so tests can hand it a made-up disk.
// The Mover, the only module that changes files, makes every change through the two changing operations at the
// end, one call per change, so a test adapter (ticket 10) can wrap any Filesystem and stop the program, or alter a
// file, between any two of them.
class Filesystem {
 public:
  virtual ~Filesystem() = default;

  // The entries directly inside a folder (not "." or ".."). An entry that vanishes while being listed is left out.
  virtual FolderListing list_folder(const std::filesystem::path& folder) const = 0;

  // Whether anything (a file, a folder, even a broken symbolic link) is at this path. On a case-insensitive disk,
  // "Report.pdf" exists when "report.pdf" does, which is what collision naming needs. Something there that may not
  // be looked at counts as existing.
  virtual bool exists(const std::filesystem::path& path) const = 0;

  // A number naming the disk the path is on, following symbolic links. A path that does not exist yet is on the
  // disk of its nearest existing parent folder, because that is where it would be created. Empty if not even "/"
  // can be read.
  virtual std::optional<std::uint64_t> disk_of(const std::filesystem::path& path) const = 0;

  // Which folder a path names, following symbolic links, as its disk and inode: "~/downloads", a trailing "/" or a
  // symbolic link to the folder all give the same answer. Empty if the path is not an existing folder.
  virtual std::optional<FolderIdentity> folder_identity(const std::filesystem::path& path) const = 0;

  // Whether a folder could never be made at this path because the path itself, or the nearest part of it that
  // exists, is something other than a folder (such as a regular file). Following symbolic links.
  virtual bool blocked_by_file(const std::filesystem::path& path) const = 0;

  // The size, modified time and identity of the plain file at this path, not following symbolic links. Empty if
  // nothing is there, it is not a plain file, or it cannot be looked at.
  virtual std::optional<FileState> file_state(const std::filesystem::path& path) const = 0;

  // A file's added, modified and (if macOS knows) last-opened dates, without following a symbolic link. Empty if
  // the file cannot be looked at (it vanished, or no permission).
  virtual std::optional<FileDates> file_dates(const std::filesystem::path& path) const = 0;

  // The path with every symbolic link in its existing part followed, and "." and ".." resolved; a part that does not
  // exist yet is kept as written. The path unchanged if even that cannot be worked out.
  virtual std::filesystem::path resolved_path(const std::filesystem::path& path) const = 0;

  // Why foldaway cannot check a destination folder, if it cannot: the error from looking at the path or a folder
  // above it (other than "not there yet"), or, for the nearest folder that exists, from looking inside it. Without
  // this, a folder foldaway may not look inside would make every name in it look free. Empty when the check can be
  // made, also when the path or a part of it is a link to nothing (the disk check deals with that).
  virtual std::error_code destination_error(const std::filesystem::path& path) const = 0;

  // The changing operations. Neither ever deletes or replaces anything.

  // Makes a folder and any missing folders above it, adding to made each folder this call itself made (highest
  // first). A folder already there is fine and is not added. Never removes anything.
  virtual std::error_code create_folders(const std::filesystem::path& folder,
                                         std::vector<std::filesystem::path>& made) = 0;

  // Moves a file to a new path on the same disk, refusing to replace anything already there: then the error is
  // file_exists, also when only the letter case differs on a case-insensitive disk. A different disk gives
  // cross_device_link (nothing is copied).
  virtual std::error_code rename_exclusive(const std::filesystem::path& from, const std::filesystem::path& to) = 0;
};

// The real disk.
class RealFilesystem final : public Filesystem {
 public:
  FolderListing list_folder(const std::filesystem::path& folder) const override;
  bool exists(const std::filesystem::path& path) const override;
  std::optional<std::uint64_t> disk_of(const std::filesystem::path& path) const override;
  std::optional<FolderIdentity> folder_identity(const std::filesystem::path& path) const override;
  bool blocked_by_file(const std::filesystem::path& path) const override;
  std::optional<FileState> file_state(const std::filesystem::path& path) const override;
  std::optional<FileDates> file_dates(const std::filesystem::path& path) const override;
  std::filesystem::path resolved_path(const std::filesystem::path& path) const override;
  std::error_code destination_error(const std::filesystem::path& path) const override;
  std::error_code create_folders(const std::filesystem::path& folder,
                                 std::vector<std::filesystem::path>& made) override;
  std::error_code rename_exclusive(const std::filesystem::path& from, const std::filesystem::path& to) override;
};

}  // namespace foldaway
