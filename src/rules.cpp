#include "rules.hpp"

#include <algorithm>
#include <optional>
#include <system_error>
#include <utility>

#include "paths.hpp"
#include "planner.hpp"
#include "text.hpp"

namespace foldaway {
namespace {

// The name a Learned rule goes by in Receipts and the Plan: "Learned rule 3 (.xyz)".
std::string learned_rule_name(const LearnedRule& rule) {
  return "Learned rule " + std::to_string(rule.id) + " (." + rule.extension + ")";
}

}  // namespace

std::string no_rules_file_text(const std::filesystem::path& path) {
  return "No rules file yet at " + path.string() +
         ". Run \"foldaway rules check\" to create the default one, and \"foldaway run --dry-run\" to see what it "
         "would move.";
}

Rules Rules::read(const std::filesystem::path& home, RulesPurpose purpose) {
  Rules rules(home, purpose);
  const std::filesystem::path path = rules_file_path(home);
  const bool creates = purpose == RulesPurpose::check || purpose == RulesPurpose::setup;
  std::error_code ec;
  // Not following links: a rules file that is a broken link is a broken rules file, not a missing one.
  const bool missing = std::filesystem::symlink_status(path, ec).type() == std::filesystem::file_type::not_found;
  LoadResult loaded;
  if (missing && (purpose == RulesPurpose::run || purpose == RulesPurpose::fix)) {
    // Files are moved only by Rules the user has a file for, never by defaults they have not seen.
    rules.problems_.push_back(no_rules_file_text(path));
    return rules;
  }
  if (missing && purpose == RulesPurpose::preview) {
    rules.notices_.push_back({RulesNotice::Kind::using_default_rules, path});
    loaded = load_rules_text(default_rules_text(), "default rules", home);
  } else {
    if (creates) {
      try {
        if (ensure_default_rules_file(path)) rules.notices_.push_back({RulesNotice::Kind::created_default_file, path});
      } catch (const std::system_error& e) {
        rules.problems_.push_back(e.what());
        return rules;
      }
    }
    loaded = load_rules_file(path, home);
  }
  if (creates) {
    // Checking and setup also look at the disk, which Config never does: a destination at or below foldaway's own data
    // folder, by any spelling or link, is a mistake (a Run would refuse every file for it).
    RealFilesystem filesystem;
    const std::filesystem::path data = data_folder(home);
    for (const Rule& rule : loaded.file.rules) {
      if (rule.destination.empty() || !at_or_below(filesystem, rule.destination, data)) continue;
      loaded.problems.push_back({rule.destination_line, rule.name,
                                 "the destination \"" + tilde_path(rule.destination, home) +
                                     "\" is in foldaway's own data folder (" + tilde_path(data, home) +
                                     "), where nothing may be moved"});
    }
    std::stable_sort(loaded.problems.begin(), loaded.problems.end(),
                     [](const Problem& a, const Problem& b) { return a.line < b.line; });
  }
  if (!loaded.ok()) {
    for (const Problem& p : loaded.problems) {
      std::string line = path.string();
      if (p.line > 0) line += ":" + std::to_string(p.line);
      line += ": ";
      if (!p.rule_name.empty()) line += "Rule \"" + p.rule_name + "\": ";
      rules.problems_.push_back(line + p.message);
    }
    rules.problems_.push_back(count(loaded.problems.size(), "problem", "problems") + " found in " + path.string());
    return rules;
  }
  rules.file_ = std::move(loaded.file);
  return rules;
}

std::vector<RulesNotice> Rules::leave_out_own_data_folder(const Filesystem& filesystem) {
  std::vector<RulesNotice> left_out;
  if (purpose_ == RulesPurpose::check) return left_out;
  const std::optional<FolderIdentity> own = filesystem.folder_identity(data_folder(home_));
  if (!own) return left_out;
  std::erase_if(file_.sources, [&](const std::filesystem::path& source) {
    if (filesystem.folder_identity(source) != own) return false;
    left_out.push_back({RulesNotice::Kind::data_folder_left_out, source});
    return true;
  });
  return left_out;
}

void Rules::add_learned_rules(const Record& record) {
  if (purpose_ == RulesPurpose::check || purpose_ == RulesPurpose::fix) return;
  for (const LearnedRule& learned : record.enabled_learned_rules()) {
    Rule rule;
    rule.name = learned_rule_name(learned);
    rule.destination = learned.destination;
    rule.extensions = {learned.extension};
    rule.learned_id = learned.id;
    file_.rules.push_back(std::move(rule));
  }
}

}  // namespace foldaway
