#pragma once
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>

namespace foldaway {

// The notification's words after a Run that moved files: the count only, never a file name. It points to `log` only
// when the Receipt was saved; otherwise it says the record is incomplete (the Moves recorded so far are kept).
std::string moved_notification_text(std::size_t moved, bool receipt_saved);

// Shows a macOS banner saying how many files a Run moved, through osascript. Best effort: any failure (no osascript,
// notifications turned off, a hang) is ignored, it never prints, and it gives up after a few seconds. Nothing depends
// on the banner being seen; `log` is the source of truth.
//
// With words_file (given only by a test hook, Hooks::notify_file in hooks.hpp), the words are added to that file
// instead, so tests never show a real banner.
void notify_moved(std::size_t moved, bool receipt_saved,
                  const std::optional<std::filesystem::path>& words_file) noexcept;

}  // namespace foldaway
