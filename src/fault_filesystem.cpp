#include "fault_filesystem.hpp"

#include <signal.h>
#include <unistd.h>

#include <cerrno>
#include <fstream>
#include <utility>

namespace foldaway {
namespace {

// SIGKILL: nothing more of the program runs, as when it crashes or is killed. What the database committed stays.
[[noreturn]] void stop() {
  ::kill(::getpid(), SIGKILL);
  ::_exit(137);  // not reached
}

}  // namespace

FaultFilesystem::FaultFilesystem(FaultSettings settings) : settings_(std::move(settings)) {}

// The denied folder answers as macOS does when its privacy grant was reset or refused: EPERM, nothing listed.
FolderListing FaultFilesystem::list_folder(const std::filesystem::path& folder) const {
  if (settings_.denied_folder && folder == *settings_.denied_folder) {
    return {{}, std::error_code(EPERM, std::generic_category())};
  }
  return real_.list_folder(folder);
}

bool FaultFilesystem::exists(const std::filesystem::path& path) const { return real_.exists(path); }

std::optional<std::uint64_t> FaultFilesystem::disk_of(const std::filesystem::path& path) const {
  return real_.disk_of(path);
}

std::optional<FolderIdentity> FaultFilesystem::folder_identity(const std::filesystem::path& path) const {
  return real_.folder_identity(path);
}

bool FaultFilesystem::blocked_by_file(const std::filesystem::path& path) const { return real_.blocked_by_file(path); }

std::optional<FileState> FaultFilesystem::file_state(const std::filesystem::path& path) const {
  return real_.file_state(path);
}

std::optional<FileDates> FaultFilesystem::file_dates(const std::filesystem::path& path) const {
  return real_.file_dates(path);
}

std::filesystem::path FaultFilesystem::resolved_path(const std::filesystem::path& path) const {
  return real_.resolved_path(path);
}

std::error_code FaultFilesystem::destination_error(const std::filesystem::path& path) const {
  return real_.destination_error(path);
}

std::error_code FaultFilesystem::create_folders(const std::filesystem::path& folder,
                                                std::vector<std::filesystem::path>& made) {
  return real_.create_folders(folder, made);
}

std::error_code FaultFilesystem::rename_exclusive(const std::filesystem::path& from, const std::filesystem::path& to) {
  ++renames_;
  if (settings_.alter_before_rename == renames_) std::ofstream(from, std::ios::binary | std::ios::app) << "!";
  if (settings_.stop_before_rename == renames_) stop();
  const std::error_code error = real_.rename_exclusive(from, to);
  if (settings_.stop_after_rename == renames_) stop();
  return error;
}

}  // namespace foldaway
