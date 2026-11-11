#include "paths.hpp"

#include <pwd.h>
#include <unistd.h>

#include <cstdlib>

namespace tidemark {

std::filesystem::path home_folder() {
  if (const char* env = std::getenv("HOME"); env && *env) return env;
  if (const passwd* pw = getpwuid(getuid()); pw && pw->pw_dir) return pw->pw_dir;
  return "/";
}

std::filesystem::path rules_file_path(const std::filesystem::path& home) {
  return home / ".config" / "tidemark" / "rules.toml";
}

std::string expand_home(const std::string& text, const std::filesystem::path& home) {
  if (text == "~") return home.string();
  if (text.starts_with("~/")) return (home / text.substr(2)).string();
  return text;
}

}  // namespace tidemark
