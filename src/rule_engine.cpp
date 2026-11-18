#include "rule_engine.hpp"

#include <fnmatch.h>

#include <algorithm>
#include <cctype>
#include <string>

namespace foldaway {
namespace {

std::string lowercase(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::tolower(c); });
  return text;
}

// The text after the last dot, lowercased; empty when there is none. A dot at the very start of the name begins a
// hidden file's name (".bashrc"), so it is not an extension.
std::string extension_of(const std::string& name) {
  const auto dot = name.rfind('.');
  if (dot == std::string::npos || dot == 0) return {};
  return lowercase(name.substr(dot + 1));
}

bool extension_matches(const Rule& rule, const FileDetails& file) {
  if (rule.extensions.empty()) return true;
  const std::string extension = extension_of(file.name);
  return std::find(rule.extensions.begin(), rule.extensions.end(), extension) != rule.extensions.end();
}

// The whole name must match the glob (fnmatch(3)), ignoring case. Both sides are lowercased rather than relying on
// FNM_CASEFOLD, which is not portable. No flags, so "*" also matches a leading dot.
bool name_glob_matches(const Rule& rule, const FileDetails& file) {
  if (!rule.name_glob) return true;
  return fnmatch(lowercase(*rule.name_glob).c_str(), lowercase(file.name).c_str(), 0) == 0;
}

// Both bounds are inclusive; a missing bound is no limit.
bool size_matches(const Rule& rule, const FileDetails& file) {
  if (rule.min_size_bytes && file.size_bytes < *rule.min_size_bytes) return false;
  if (rule.max_size_bytes && file.size_bytes > *rule.max_size_bytes) return false;
  return true;
}

// Age is `now` minus the modified date. A day is exactly 24 hours and the bound is inclusive. A file modified in
// the future has a negative age, so it is never old enough.
bool age_matches(const Rule& rule, const FileDetails& file, std::chrono::system_clock::time_point now) {
  if (!rule.min_age_days) return true;
  return now - file.modified >= std::chrono::hours(24) * *rule.min_age_days;
}

}  // namespace

const Rule* first_matching_rule(const FileDetails& file, std::span<const Rule> rules,
                                std::chrono::system_clock::time_point now) {
  for (const Rule& rule : rules) {
    if (extension_matches(rule, file) && name_glob_matches(rule, file) && size_matches(rule, file) &&
        age_matches(rule, file, now)) {
      return &rule;
    }
  }
  return nullptr;
}

}  // namespace foldaway
