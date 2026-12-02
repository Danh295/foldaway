#include "config.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <system_error>

#include <toml++/toml.hpp>

#include "paths.hpp"

namespace foldaway {
namespace {

constexpr const char* kDefaultRules = R"(# Foldaway rules. Check this file any time with: foldaway rules check
#
# Source folders: the folders Foldaway sorts. Only files directly inside them are considered.
# If you leave this out, it is ["~/Downloads"].
sources = ["~/Downloads"]

# Idle time: a file is moved only once the latest of when it was added, last changed and (if macOS knows) last
# opened is at least this many hours ago. If you leave this out, it is 24. A Rule can set its own idle_hours.
idle_hours = 24

# Each [[rule]] is a named Rule. The first Rule that matches a file, in the order written here, wins.
#
#   name            required, and must be different for every Rule
#   destination     required: an absolute path, or one starting with "~/"; ".." is not allowed
#   extensions      optional: a file matches if its extension is any one of these (no dot, any letter case)
#   name_glob       optional: a name glob such as "*invoice*", matched against the file name
#   min_size_bytes  optional: the file is at least this big
#   max_size_bytes  optional: the file is at most this big
#   idle_hours      optional: how long a matching file must sit idle before it is moved (this Rule's own idle
#                   time; if left out, the top-level idle_hours below applies)
#
# A Rule with no conditions matches every file, so put it last.

[[rule]]
name = "Images"
destination = "~/Downloads/Images"
extensions = ["jpg", "jpeg", "png", "gif", "heic", "webp"]

[[rule]]
name = "PDFs"
destination = "~/Downloads/PDFs"
extensions = ["pdf"]

[[rule]]
name = "Archives"
destination = "~/Downloads/Archives"
extensions = ["zip", "tar", "gz", "tgz", "7z", "rar"]

[[rule]]
name = "Installers"
destination = "~/Downloads/Installers"
extensions = ["dmg", "pkg"]
)";

const std::set<std::string> kTopLevelKeys{"sources", "idle_hours", "rule"};
const std::set<std::string> kRuleKeys{"name",           "destination",    "extensions",   "name_glob",
                                      "min_size_bytes", "max_size_bytes", "idle_hours"};

int line_of(const toml::node& node) { return static_cast<int>(node.source().begin.line); }

// Returns why a destination or Source folder path is not allowed, or an empty string if it is fine.
// Only a whole ".." path component is rejected, so a name such as "a..b" is allowed.
std::string path_problem(const std::string& text) {
  if (!(text.starts_with("/") || text.starts_with("~/"))) return "must be an absolute path or start with \"~/\"";
  std::istringstream parts(text);
  for (std::string part; std::getline(parts, part, '/');) {
    if (part == "..") return "must not contain \"..\"";
  }
  return "";
}

std::string lowercase(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

class Loader {
 public:
  Loader(const std::filesystem::path& home, LoadResult& out) : home_(home), out_(out) {}

  void load(const toml::table& root) {
    for (auto&& [key, value] : root) {
      if (!kTopLevelKeys.contains(std::string(key.str()))) {
        add(static_cast<int>(key.source().begin.line), "",
            "unknown field \"" + std::string(key.str()) + "\" (the top-level fields are \"sources\", \"idle_hours\" and [[rule]])");
      }
    }
    if (auto hours = number(root, "idle_hours", "")) out_.file.idle_hours = static_cast<std::int64_t>(*hours);
    if (const toml::node* sources = root.get("sources")) load_sources(*sources);
    if (out_.file.sources.empty() && !root.contains("sources")) {
      out_.file.sources.push_back(expand("~/Downloads"));
      source_texts_.push_back("~/Downloads");
    }

    if (const toml::node* rules = root.get("rule")) {
      const toml::array* list = rules->as_array();
      if (!list || !list->is_array_of_tables()) {
        add(line_of(*rules), "", "\"rule\" must be written as [[rule]] sections");
      } else {
        for (const toml::node& item : *list) load_rule(*item.as_table());
      }
    }
  }

 private:
  void add(int line, std::string rule, std::string message) {
    out_.problems.push_back({line, std::move(rule), std::move(message)});
  }
  std::filesystem::path expand(const std::string& text) const { return expand_home(text, home_); }

  void load_sources(const toml::node& node) {
    const toml::array* list = node.as_array();
    if (!list) {
      add(line_of(node), "", "\"sources\" must be a list of Source folders, such as [\"~/Downloads\"]");
      return;
    }
    if (list->empty()) add(line_of(node), "", "\"sources\" must name at least one Source folder");
    for (const toml::node& item : *list) {
      const toml::value<std::string>* text = item.as_string();
      if (!text) {
        add(line_of(item), "", "each Source folder must be text");
        continue;
      }
      if (std::string why = path_problem(text->get()); !why.empty()) {
        add(line_of(item), "", "Source folder \"" + text->get() + "\" " + why);
        continue;
      }
      out_.file.sources.push_back(expand(text->get()));
      source_texts_.push_back(text->get());
    }
  }

  // "a/b/" and "a/./b" are the same folder as "a/b"; links are not followed (Config never reads the disk).
  static std::filesystem::path tidy(const std::filesystem::path& p) {
    std::filesystem::path out = p.lexically_normal();
    if (!out.has_filename() && out.has_relative_path()) out = out.parent_path();
    return out;
  }

  // A destination that is itself a Source folder would have its sorted files sorted again on the next Run. A
  // destination merely inside a Source folder is fine: only files directly inside a Source folder are considered.
  // Letter case is ignored (A-Z), because most Mac disks treat "~/desktop" and "~/Desktop" as one folder.
  void check_destination_is_not_a_source(const std::filesystem::path& destination, int line,
                                         const std::string& label, const std::string& written) {
    const std::string wanted = lowercase(tidy(destination).string());
    for (std::size_t i = 0; i < out_.file.sources.size(); ++i) {
      if (lowercase(tidy(out_.file.sources[i]).string()) == wanted) {
        add(line, label, "the destination \"" + written + "\" is also a Source folder (" + source_texts_[i] +
                             "), so files sorted there would be sorted again");
        return;
      }
    }
  }

  void load_rule(const toml::table& table) {
    Rule rule;
    rule.line = line_of(table);

    std::string label;  // the Rule's name for messages, once known
    if (const toml::node* n = table.get("name")) {
      if (const auto* s = n->as_string(); s && !s->get().empty()) {
        rule.name = s->get();
        label = rule.name;
        auto [it, inserted] = names_.emplace(rule.name, rule.line);
        if (!inserted) {
          add(line_of(*n), label, "duplicate Rule name (already used by the Rule at line " +
                                      std::to_string(it->second) + ")");
        }
      } else {
        add(line_of(*n), "", "a Rule's name must be non-empty text");
      }
    } else {
      add(rule.line, "", "this Rule has no name");
    }

    for (auto&& [key, value] : table) {
      if (!kRuleKeys.contains(std::string(key.str()))) {
        add(static_cast<int>(key.source().begin.line), label,
            "unknown field \"" + std::string(key.str()) + "\" (allowed: name, destination, extensions, name_glob, "
            "min_size_bytes, max_size_bytes, idle_hours)");
      }
    }

    if (const toml::node* n = table.get("destination")) {
      const auto* s = n->as_string();
      if (!s) {
        add(line_of(*n), label, "the destination must be text");
      } else if (std::string why = path_problem(s->get()); !why.empty()) {
        add(line_of(*n), label, "the destination \"" + s->get() + "\" " + why);
      } else {
        rule.destination = expand(s->get());
        rule.destination_line = line_of(*n);
        check_destination_is_not_a_source(rule.destination, line_of(*n), label, s->get());
      }
    } else {
      add(rule.line, label, "this Rule has no destination");
    }

    if (const toml::node* n = table.get("extensions")) {
      const toml::array* list = n->as_array();
      if (!list) {
        add(line_of(*n), label, "\"extensions\" must be a list of text, such as [\"pdf\", \"txt\"]");
      } else {
        for (const toml::node& item : *list) {
          const auto* s = item.as_string();
          if (!s || s->get().empty()) {
            add(line_of(item), label, "each extension must be non-empty text");
          } else if (s->get().starts_with(".")) {
            add(line_of(item), label, "extension \"" + s->get() + "\" must be written without the leading dot");
          } else {
            rule.extensions.push_back(lowercase(s->get()));
          }
        }
      }
    }

    if (const toml::node* n = table.get("name_glob")) {
      if (const auto* s = n->as_string(); s && !s->get().empty()) {
        rule.name_glob = s->get();
      } else {
        add(line_of(*n), label, "\"name_glob\" must be non-empty text");
      }
    }

    rule.min_size_bytes = number(table, "min_size_bytes", label);
    rule.max_size_bytes = number(table, "max_size_bytes", label);
    if (rule.min_size_bytes && rule.max_size_bytes && *rule.min_size_bytes > *rule.max_size_bytes) {
      add(line_of(*table.get("min_size_bytes")), label, "\"min_size_bytes\" is bigger than \"max_size_bytes\"");
    }
    if (auto hours = number(table, "idle_hours", label)) rule.idle_hours = static_cast<std::int64_t>(*hours);

    out_.file.rules.push_back(std::move(rule));
  }

  // Reads a whole, non-negative number. 30.0 and "30" are rejected: only a TOML integer is accepted.
  std::optional<std::uint64_t> number(const toml::table& table, const char* key, const std::string& label) {
    const toml::node* n = table.get(key);
    if (!n) return std::nullopt;
    const auto* v = n->as_integer();
    if (!v) {
      add(line_of(*n), label, std::string("\"") + key + "\" must be a whole number");
      return std::nullopt;
    }
    if (v->get() < 0) {
      add(line_of(*n), label, std::string("\"") + key + "\" must not be negative");
      return std::nullopt;
    }
    return static_cast<std::uint64_t>(v->get());
  }

  const std::filesystem::path& home_;
  LoadResult& out_;
  std::map<std::string, int> names_;
  std::vector<std::string> source_texts_;  // each Source folder as written, parallel to out_.file.sources
};

}  // namespace

LoadResult load_rules_file(const std::filesystem::path& path, const std::filesystem::path& home) {
  LoadResult result;

  std::ifstream in(path, std::ios::binary);
  if (!in) {
    std::error_code ec;
    bool exists = std::filesystem::exists(path, ec);
    result.problems.push_back(
        {0, "", exists ? "the rules file cannot be read" : "the rules file does not exist"});
    return result;
  }
  std::stringstream text;
  text << in.rdbuf();
  return load_rules_text(text.str(), path.string(), home);
}

const char* default_rules_text() { return kDefaultRules; }

LoadResult load_rules_text(const std::string& text, const std::string& source_name,
                           const std::filesystem::path& home) {
  LoadResult result;
  toml::table root;
  try {
    root = toml::parse(text, source_name);
  } catch (const toml::parse_error& e) {
    result.problems.push_back({static_cast<int>(e.source().begin.line), "",
                               "not valid TOML: " + std::string(e.description())});
    return result;
  }

  Loader(home, result).load(root);
  return result;
}

std::string frozen_rule(const Rule& rule, std::int64_t idle_hours) {
  // toml++ writes the text, so names and paths with quotes or control characters are escaped correctly.
  toml::table table;
  table.insert("name", rule.name);
  table.insert("destination", rule.destination.string());
  if (!rule.extensions.empty()) {
    toml::array extensions;
    for (const std::string& e : rule.extensions) extensions.push_back(e);
    table.insert("extensions", std::move(extensions));
  }
  if (rule.name_glob) table.insert("name_glob", *rule.name_glob);
  // Sizes beyond what TOML's signed numbers hold cannot come from a rules file, which is read with the same limit.
  const auto as_toml_number = [](std::uint64_t n) {
    return static_cast<std::int64_t>(std::min<std::uint64_t>(n, std::numeric_limits<std::int64_t>::max()));
  };
  if (rule.min_size_bytes) table.insert("min_size_bytes", as_toml_number(*rule.min_size_bytes));
  if (rule.max_size_bytes) table.insert("max_size_bytes", as_toml_number(*rule.max_size_bytes));
  table.insert("idle_hours", idle_hours);
  std::ostringstream text;
  text << table;
  return text.str();
}

std::string frozen_fix(const std::filesystem::path& folder) {
  toml::table table;
  table.insert("fix", true);
  table.insert("destination", folder.string());
  std::ostringstream text;
  text << table;
  return text.str();
}

bool ensure_default_rules_file(const std::filesystem::path& path) {
  std::filesystem::create_directories(path.parent_path());
  // O_EXCL: if the file is already there (valid or not), this fails and nothing is overwritten.
  int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0644);
  if (fd < 0) {
    if (errno == EEXIST) return false;
    throw std::system_error(errno, std::generic_category(), "cannot create " + path.string());
  }
  const std::string text = kDefaultRules;
  size_t written = 0;
  while (written < text.size()) {
    ssize_t n = ::write(fd, text.data() + written, text.size() - written);
    if (n < 0 && errno == EINTR) continue;
    if (n < 0) {
      int saved = errno;
      ::close(fd);
      throw std::system_error(saved, std::generic_category(), "cannot write " + path.string());
    }
    written += static_cast<size_t>(n);
  }
  ::close(fd);
  return true;
}

}  // namespace foldaway
