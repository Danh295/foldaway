#include "fault_filesystem.hpp"

#ifdef FOLDAWAY_TEST_HOOKS
#include <signal.h>
#include <unistd.h>

#include <cerrno>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <string_view>
#include <utility>
#endif

namespace foldaway {

#ifndef FOLDAWAY_TEST_HOOKS

std::unique_ptr<Filesystem> command_filesystem() { return std::make_unique<RealFilesystem>(); }

#else

namespace {

// A whole number from 1 up in the named environment variable, or nothing.
std::optional<int> attempt_from(const char* variable) {
  const char* text = std::getenv(variable);
  if (!text) return std::nullopt;
  const std::string_view value(text);
  int n = 0;
  const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), n);
  if (error != std::errc() || end != value.data() + value.size() || n < 1) return std::nullopt;
  return n;
}

// The real disk, with faults around its rename: the program stops (as if it crashed or was killed) or the file is
// changed, at a chosen rename attempt; and one folder may be denied as a missing macOS grant denies it. Everything
// else passes straight through.
class FaultFilesystem final : public Filesystem {
 public:
  FaultFilesystem(std::optional<int> stop_before, std::optional<int> stop_after, std::optional<int> alter_before,
                  std::optional<std::filesystem::path> denied)
      : stop_before_(stop_before), stop_after_(stop_after), alter_before_(alter_before), denied_(std::move(denied)) {}

  // The denied folder answers as macOS does when its privacy grant was reset or refused: EPERM, nothing listed.
  FolderListing list_folder(const std::filesystem::path& folder) const override {
    if (denied_ && folder == *denied_) return {{}, std::error_code(EPERM, std::generic_category())};
    return real_.list_folder(folder);
  }
  bool exists(const std::filesystem::path& path) const override { return real_.exists(path); }
  std::optional<std::uint64_t> disk_of(const std::filesystem::path& path) const override {
    return real_.disk_of(path);
  }
  std::optional<FolderIdentity> folder_identity(const std::filesystem::path& path) const override {
    return real_.folder_identity(path);
  }
  bool blocked_by_file(const std::filesystem::path& path) const override { return real_.blocked_by_file(path); }
  std::optional<FileState> file_state(const std::filesystem::path& path) const override {
    return real_.file_state(path);
  }
  std::optional<FileDates> file_dates(const std::filesystem::path& path) const override {
    return real_.file_dates(path);
  }
  std::filesystem::path resolved_path(const std::filesystem::path& path) const override {
    return real_.resolved_path(path);
  }
  std::error_code destination_error(const std::filesystem::path& path) const override {
    return real_.destination_error(path);
  }
  std::error_code create_folders(const std::filesystem::path& folder,
                                 std::vector<std::filesystem::path>& made) override {
    return real_.create_folders(folder, made);
  }
  std::error_code rename_exclusive(const std::filesystem::path& from, const std::filesystem::path& to) override {
    ++renames_;
    if (alter_before_ == renames_) std::ofstream(from, std::ios::binary | std::ios::app) << "!";
    if (stop_before_ == renames_) stop();
    const std::error_code error = real_.rename_exclusive(from, to);
    if (stop_after_ == renames_) stop();
    return error;
  }

 private:
  // SIGKILL: nothing more of the program runs, as when it crashes or is killed. What the database committed stays.
  [[noreturn]] static void stop() {
    ::kill(::getpid(), SIGKILL);
    ::_exit(137);  // not reached
  }

  RealFilesystem real_;
  std::optional<int> stop_before_;
  std::optional<int> stop_after_;
  std::optional<int> alter_before_;
  std::optional<std::filesystem::path> denied_;
  int renames_ = 0;
};

// The folder named by FOLDAWAY_TEST_DENY_FOLDER, or nothing.
std::optional<std::filesystem::path> denied_folder() {
  const char* text = std::getenv("FOLDAWAY_TEST_DENY_FOLDER");
  if (!text || !*text) return std::nullopt;
  return std::filesystem::path(text);
}

}  // namespace

std::unique_ptr<Filesystem> command_filesystem() {
  return std::make_unique<FaultFilesystem>(attempt_from("FOLDAWAY_TEST_STOP_BEFORE_RENAME"),
                                           attempt_from("FOLDAWAY_TEST_STOP_AFTER_RENAME"),
                                           attempt_from("FOLDAWAY_TEST_ALTER_BEFORE_RENAME"), denied_folder());
}

#endif

}  // namespace foldaway
