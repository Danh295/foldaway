#pragma once
#include <concepts>
#include <string>
#include <string_view>
#include <utility>

namespace foldaway {

// Small text helpers shared by the commands' words and the name comparisons. The kit's other half is in paths.hpp: a
// path printed on its own goes through display_path (shortened with "~" and escaped); a path inside a message that is
// escaped as a whole goes through tilde_path (shortened only), so nothing is escaped twice.

// A number and the word for it: "1 file", "0 files", "2 files". one is used only for exactly 1.
template <std::integral N>
std::string count(N n, std::string_view one, std::string_view many) {
  return std::to_string(n) + " " + std::string(n == 1 ? one : many);
}

// The text with A-Z made a-z; every other byte (any letter outside plain ASCII included) is left as it is.
std::string lowercase(std::string text);

// A name folded the way a case-insensitive Mac disk compares names: accents written as one letter or as a letter
// plus a combining mark are made the same (Unicode decomposed form), then letter case is folded for every
// alphabet, not just A-Z. Text that is not valid UTF-8 falls back to A-Z lowercasing.
std::string fold_name(const std::string& text);

// What file names sort by, in the order people read them, as Finder lists a folder: the folded name first (letter case
// and accent spelling ignored), then the name's own bytes, so names that fold the same (possible on a case-sensitive
// disk) still come in one fixed order and the order never changes between runs. Compare two keys with <.
std::pair<std::string, std::string> name_order_key(const std::string& name);

}  // namespace foldaway
