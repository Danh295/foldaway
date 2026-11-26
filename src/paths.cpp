#include "paths.hpp"

#include <pwd.h>
#include <unistd.h>

#include <cstdlib>

namespace foldaway {

std::filesystem::path home_folder() {
  if (const char* env = std::getenv("HOME"); env && *env) return env;
  if (const passwd* pw = getpwuid(getuid()); pw && pw->pw_dir) return pw->pw_dir;
  return "/";
}

std::filesystem::path rules_file_path(const std::filesystem::path& home) {
  return home / ".config" / "foldaway" / "rules.toml";
}

std::string expand_home(const std::string& text, const std::filesystem::path& home) {
  if (text == "~") return home.string();
  if (text.starts_with("~/")) return (home / text.substr(2)).string();
  return text;
}

std::string display_path(const std::filesystem::path& path, const std::filesystem::path& home) {
  const std::string text = path.string();
  std::string base = home.string();
  while (base.size() > 1 && base.ends_with('/')) base.pop_back();
  if (base.empty() || base == "/") return text;
  if (text == base) return "~";
  if (text.starts_with(base + "/")) return "~" + text.substr(base.size());
  return text;
}

}  // namespace foldaway
