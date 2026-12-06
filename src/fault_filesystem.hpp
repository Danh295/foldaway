#pragma once
#include <filesystem>
#include <optional>

#include "filesystem.hpp"

namespace foldaway {

// Where the fault-injecting Filesystem steps in. Rename attempts are counted from 1. Filled in only by the hooks
// module (hooks.hpp), and only in a build with test hooks.
struct FaultSettings {
  std::optional<int> stop_before_rename;   // the program is killed just before this rename attempt
  std::optional<int> stop_after_rename;    // the program is killed just after this rename attempt
  std::optional<int> alter_before_rename;  // "!" is appended to the file just before this attempt (before a stop at
                                           // the same attempt)
  std::optional<std::filesystem::path> denied_folder;  // listing exactly this folder fails with EPERM, as for a
                                                       // missing macOS grant
};

// The real disk, with faults around its rename: the program stops (as if it crashed or was killed) or the file is
// changed, at a chosen rename attempt; and one folder may be denied as a missing macOS grant denies it. Everything
// else passes straight through. Lets the tests stop the program at a chosen moment and restart it (ticket 10). Built
// only with test hooks; made only through command_filesystem (hooks.hpp).
class FaultFilesystem final : public Filesystem {
 public:
  explicit FaultFilesystem(FaultSettings settings);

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

 private:
  RealFilesystem real_;
  FaultSettings settings_;
  int renames_ = 0;
};

}  // namespace foldaway
