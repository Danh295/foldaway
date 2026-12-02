#pragma once
#include <filesystem>
#include <optional>
#include <string>

namespace foldaway {

// The user's home folder: $HOME if set and non-empty, otherwise the account database. Called once, by the CLI.
// Deliberately no XDG_CONFIG_HOME: the spec fixes the rules file location, and honouring other variables would
// let the real environment leak past the test harness.
std::filesystem::path home_folder();

// <home>/.config/foldaway/rules.toml
std::filesystem::path rules_file_path(const std::filesystem::path& home);

// <home>/Library/Application Support/Foldaway, which holds the database and the lock file.
std::filesystem::path data_folder(const std::filesystem::path& home);
std::filesystem::path database_file_path(const std::filesystem::path& home);  // <data folder>/foldaway.db
std::filesystem::path lock_file_path(const std::filesystem::path& home);      // <data folder>/foldaway.lock

// "~/x" becomes "<home>/x" and "~" becomes "<home>"; anything else is returned unchanged.
std::string expand_home(const std::string& text, const std::filesystem::path& home);

// The reverse, for output: "<home>/x" is shown as "~/x" and "<home>" as "~"; anything else is shown in full. Control
// characters are escaped (see printable), so the result is for printing only, never for finding the file again.
std::string display_path(const std::filesystem::path& path, const std::filesystem::path& home);
// display_path without the escaping, for text that is escaped as a whole when printed (such as a problem message),
// so nothing is escaped twice.
std::string tilde_path(const std::filesystem::path& path, const std::filesystem::path& home);

}  // namespace foldaway
