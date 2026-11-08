#pragma once
#include <filesystem>
#include <optional>
#include <string>

namespace stowaway {

// The user's home folder: $HOME if set and non-empty, otherwise the account database. Called once, by the CLI.
// Deliberately no XDG_CONFIG_HOME: the spec fixes the rules file location, and honouring other variables would
// let the real environment leak past the test harness.
std::filesystem::path home_folder();

// <home>/.config/stowaway/rules.toml
std::filesystem::path rules_file_path(const std::filesystem::path& home);

// "~/x" becomes "<home>/x" and "~" becomes "<home>"; anything else is returned unchanged.
std::string expand_home(const std::string& text, const std::filesystem::path& home);

}  // namespace stowaway
