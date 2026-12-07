#include "hooks.hpp"

#ifdef FOLDAWAY_TEST_HOOKS
#include <charconv>
#include <cstdlib>
#include <string_view>
#endif

namespace foldaway {

#ifndef FOLDAWAY_TEST_HOOKS

Hooks read_hooks() { return {}; }

std::unique_ptr<Filesystem> command_filesystem(const Hooks&) { return std::make_unique<RealFilesystem>(); }

#else

namespace {

// The variable's text, or nothing when it is not set.
std::optional<std::string_view> variable(const char* name) {
  const char* text = std::getenv(name);
  if (!text) return std::nullopt;
  return std::string_view(text);
}

// The variable's text when it is set and not empty.
std::optional<std::string> non_empty(const char* name) {
  const std::optional<std::string_view> text = variable(name);
  if (!text || text->empty()) return std::nullopt;
  return std::string(*text);
}

// A whole number from 0 up, written with nothing else, or nothing.
std::optional<unsigned> whole_number(const char* name) {
  const std::optional<std::string_view> text = variable(name);
  if (!text || text->empty()) return std::nullopt;
  unsigned n = 0;
  const auto [end, error] = std::from_chars(text->data(), text->data() + text->size(), n);
  if (error != std::errc() || end != text->data() + text->size()) return std::nullopt;
  return n;
}

std::optional<std::chrono::seconds> settle_wait() {
  const std::optional<unsigned> seconds = whole_number("FOLDAWAY_TEST_SETTLE_SECONDS");
  if (!seconds || *seconds > 60) return std::nullopt;
  return std::chrono::seconds(*seconds);
}

// A rename attempt, counted from 1.
std::optional<int> attempt(const char* name) {
  const std::optional<std::string_view> text = variable(name);
  if (!text) return std::nullopt;
  int n = 0;
  const auto [end, error] = std::from_chars(text->data(), text->data() + text->size(), n);
  if (error != std::errc() || end != text->data() + text->size() || n < 1) return std::nullopt;
  return n;
}

}  // namespace

Hooks read_hooks() {
  Hooks hooks;
  hooks.settle_wait = settle_wait();
  hooks.assume_terminal = variable("FOLDAWAY_TEST_ASSUME_TERMINAL") == "1";
  if (const auto file = non_empty("FOLDAWAY_TEST_NOTIFY_FILE")) hooks.notify_file = *file;
  hooks.launchctl = non_empty("FOLDAWAY_TEST_LAUNCHCTL");
  hooks.fault.stop_before_rename = attempt("FOLDAWAY_TEST_STOP_BEFORE_RENAME");
  hooks.fault.stop_after_rename = attempt("FOLDAWAY_TEST_STOP_AFTER_RENAME");
  hooks.fault.alter_before_rename = attempt("FOLDAWAY_TEST_ALTER_BEFORE_RENAME");
  if (const auto folder = non_empty("FOLDAWAY_TEST_DENY_FOLDER")) hooks.fault.denied_folder = *folder;
  return hooks;
}

std::unique_ptr<Filesystem> command_filesystem(const Hooks& hooks) {
  return std::make_unique<FaultFilesystem>(hooks.fault);
}

#endif

}  // namespace foldaway
