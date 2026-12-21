// The Record: what foldaway has saved, read in glossary words. The database is its private adapter, which turns the
// stored words into Move states, Run kinds and Run states; Skip reasons stay stored as their display words, and the
// only match on that text is here (and in the status query the database runs with these words).
#include "record.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <system_error>
#include <utility>

#include "database.hpp"
#include "paths.hpp"
#include "planner.hpp"
#include "text.hpp"

namespace foldaway {
namespace {

// A path as a Mac disk compares it: the folder above with its links followed (so /var and /private/var agree) and
// the name folded. Never looks at the file itself, which may be gone.
std::string path_key(const std::filesystem::path& path) {
  const std::filesystem::path normal = path.lexically_normal();
  std::error_code ec;
  std::filesystem::path folder = std::filesystem::weakly_canonical(normal.parent_path(), ec);
  if (ec) folder = normal.parent_path();
  return fold_name((folder / normal.filename()).string());
}

}  // namespace

FileLookup FileLookup::by_name(const std::string& name) {
  FileLookup lookup;
  lookup.folded_name_ = fold_name(name);
  return lookup;
}

FileLookup FileLookup::by_path(const std::filesystem::path& absolute) {
  FileLookup lookup;
  lookup.folded_name_ = fold_name(absolute.filename().string());
  lookup.path_key_ = path_key(absolute);
  return lookup;
}

FileLookup FileLookup::typed(const std::string& text, const std::filesystem::path& home) {
  if (text.find('/') == std::string::npos) return by_name(text);
  std::filesystem::path path = expand_home(text, home);
  std::error_code ec;
  if (path.is_relative()) {
    const std::filesystem::path absolute = std::filesystem::absolute(path, ec);
    if (!ec) path = absolute;
  }
  path = path.lexically_normal();
  if (!path.has_filename() && path.has_relative_path()) path = path.parent_path();
  return by_path(path);
}

bool FileLookup::matches(const std::filesystem::path& path) const {
  if (fold_name(path.filename().string()) != folded_name_) return false;
  return !path_key_ || path_key(path) == *path_key_;
}

bool is_move_failure(const std::string& reason) {
  const std::string words = describe(SkipReason::move_failed);
  return reason == words || reason.starts_with(words + " (");
}

void SkipTally::add(const std::string& reason, const std::string& name, const std::string& detail) {
  auto [it, added] = index_.try_emplace(reason, counts_.size());
  if (added) counts_.push_back({.reason = reason, .count = 0, .examples = {}});
  SkipCount& skip = counts_[it->second];
  ++skip.count;
  if (skip.examples.size() < SkipCount::kExamples) {
    std::string example = name;
    if (!detail.empty()) example += " (" + detail + ")";
    skip.examples.push_back(std::move(example));
  }
}

namespace {

ReceiptFacts receipt_facts(RunRecord&& run) {
  ReceiptFacts facts;
  facts.id = run.id;
  facts.kind = run.kind;
  facts.state = run.state;
  facts.started_at = run.started_at;
  facts.undid = run.undid;
  std::map<std::pair<std::string, std::filesystem::path>, std::size_t> group_of;
  // A finished Run saved what it left alone as it finished. An unfinished one has saved only its refused Moves so
  // far, each with its reason stored as "words (detail)", which are shown instead.
  const bool finished = run.state == RunState::finished;
  SkipTally refused;
  for (MoveRecord& m : run.moves) {
    if (m.state == MoveState::planned) ++facts.unfinished;
    if (m.state == MoveState::undone) ++facts.put_back;
    if (m.state == MoveState::failed && !finished) {
      const std::size_t split = m.reason.find(" (");
      const bool bracketed = split != std::string::npos && m.reason.ends_with(")");
      refused.add(m.reason.substr(0, split), m.original.filename().string(),
                  bracketed ? m.reason.substr(split + 2, m.reason.size() - split - 3) : "");
    }
    if (m.state == MoveState::needs_review) {
      if (m.resolved) {
        ++facts.resolved;
      } else {
        facts.needs_review.push_back(m);
      }
    }
    if (!counts_as_moved(m.state)) continue;
    ++facts.moved;
    std::filesystem::path folder = m.destination.parent_path();
    auto [it, added] = group_of.try_emplace({m.rule_name, folder}, facts.groups.size());
    if (added) facts.groups.push_back({m.rule_name, std::move(folder), {}});
    facts.groups[it->second].moves.push_back(std::move(m));
  }
  // Each group's files as the Plan now lists them: by the folder they came from (in the order each folder first
  // appears), then in the order people read names. A Run planned before that order (or an undo of one) is shown the
  // same way. Names that are the same keep the order they were planned in.
  for (ReceiptFacts::Group& g : facts.groups) {
    std::map<std::filesystem::path, std::size_t> folder_place;
    std::vector<std::pair<std::pair<std::size_t, std::pair<std::string, std::string>>, MoveRecord>> sorted;
    sorted.reserve(g.moves.size());
    for (MoveRecord& m : g.moves) {
      const std::size_t place = folder_place.try_emplace(m.original.parent_path(), folder_place.size()).first->second;
      sorted.push_back({{place, name_order_key(m.original.filename().string())}, std::move(m)});
    }
    std::stable_sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    g.moves.clear();
    for (auto& [key, m] : sorted) g.moves.push_back(std::move(m));
  }
  facts.left_alone = std::move(run.skips);
  for (SkipCount& s : refused.take()) facts.left_alone.push_back(std::move(s));
  // An undo Run cannot itself be undone; any other is undoable while some file is still where it put it.
  facts.undoable = facts.kind != RunKind::undo && facts.moved > facts.put_back;
  return facts;
}

}  // namespace

std::vector<ReceiptFacts> Record::receipts() const {
  std::vector<ReceiptFacts> receipts;
  for (RunRecord& run : database_->runs_newest_first()) receipts.push_back(receipt_facts(std::move(run)));
  return receipts;
}

StatusFacts Record::status() const {
  Database::StatusRecord stored = database_->status(describe(SkipReason::move_failed));
  StatusFacts facts;
  if (stored.last_run) {
    Database::StatusRecord::LastRun& run = *stored.last_run;
    StatusFacts::LastRun last{run.id, run.kind, run.state, run.started_at, run.moved, run.undone, {}};
    for (MoveRecord& m : run.failed) {
      if (is_move_failure(m.reason)) last.failed_moves.push_back(std::move(m));
    }
    facts.last_run = std::move(last);
  }
  facts.last_error = std::move(stored.last_error);
  facts.needs_review = std::move(stored.needs_review);
  facts.backlog_cutoff = database_->backlog_cutoff();
  return facts;
}

std::optional<ReviewMove> Record::move_for_review(std::int64_t move_id) const {
  return database_->move_for_review(move_id);
}

std::vector<ReviewHold> Record::holds() const { return database_->paths_needing_review(); }

std::vector<LearnedRule> Record::learned_rules() const { return database_->learned_rules(); }

std::vector<LearnedRule> Record::enabled_learned_rules() const {
  std::vector<LearnedRule> enabled;
  for (LearnedRule& rule : database_->learned_rules()) {
    if (rule.enabled) enabled.push_back(std::move(rule));
  }
  return enabled;
}

std::vector<LearnedRule> Record::learned_rules_added_by(std::int64_t run_id) const {
  return database_->learned_rules_added_by(run_id);
}

std::optional<Time> Record::backlog_cutoff() const { return database_->backlog_cutoff(); }

void Record::resolve_review(std::int64_t move_id, Time at) { database_->resolve_review(move_id, at); }

void Record::keep_backlog_cutoff(Time at) { database_->keep_backlog_cutoff(at); }

void Record::clear_backlog_cutoff() { database_->clear_backlog_cutoff(); }

LearnedRuleAdded Record::add_learned_rule(const std::string& extension, const std::filesystem::path& destination,
                                          std::int64_t run_id, Time at) {
  LearnedRuleAdded added;
  added.id = database_->add_learned_rule(extension, destination, run_id, at, added.switched_off);
  return added;
}

std::optional<LearnedRuleSwitched> Record::switch_learned_rule(std::int64_t id, bool on) {
  std::vector<LearnedRule> off;
  std::optional<LearnedRule> rule = database_->switch_learned_rule(id, on, off);
  if (!rule) return std::nullopt;
  return LearnedRuleSwitched{std::move(*rule), std::move(off)};
}

void Record::save_last_error(const std::vector<std::string>& lines, Time at) {
  if (lines.empty()) {
    database_->clear_last_error();
  } else {
    database_->record_last_error(lines, at);
  }
}

std::optional<RunKind> Record::run_kind(std::int64_t run_id) const { return database_->run_kind(run_id); }

std::optional<std::int64_t> Record::latest_undoable_run() const { return database_->latest_undoable_run(); }

std::vector<FileStory> Record::file_stories(const FileLookup& lookup) const {
  const std::vector<RunRecord> runs = database_->runs_newest_first();
  // Every Move of a sort or fix Run, oldest first. An undo Run's Moves are told through "put back by Run N".
  struct Step {
    const RunRecord* run = nullptr;
    const MoveRecord* move = nullptr;
  };
  std::vector<Step> moves;
  for (const RunRecord& run : runs) {
    if (run.kind == RunKind::undo) continue;
    for (const MoveRecord& m : run.moves) moves.push_back({&run, &m});
  }
  std::sort(moves.begin(), moves.end(), [](const Step& a, const Step& b) { return a.move->id < b.move->id; });

  // A Move that carried the file to its destination. An undone one counts: a fix can only start from a done Move's
  // destination (fix refuses any other file outside a Source folder), and undoing that fix later marks the Move it
  // replaced undone too, so the chain must still pass through it.
  const auto happened = [](const MoveRecord& m) { return counts_as_moved(m.state); };

  // previous[i]: the Move a fix Move i carried on from (the latest earlier Move that happened and ended where i
  // started); next is the reverse.
  std::vector<std::optional<std::size_t>> previous(moves.size());
  std::map<std::size_t, std::size_t> next;
  for (std::size_t i = 0; i < moves.size(); ++i) {
    // A fix Move that did not happen (failed, unfinished, needs review) stands as its own story, so it never takes
    // the place of a later fix of the same file that did.
    if (moves[i].run->kind != RunKind::fix || !happened(*moves[i].move)) continue;
    // Names are compared first and whole paths (which look at the disk) only when the names agree, so a long history
    // costs little.
    const std::string name = fold_name(moves[i].move->original.filename().string());
    std::optional<std::string> start;
    for (std::size_t j = i; j-- > 0;) {
      if (!happened(*moves[j].move) || fold_name(moves[j].move->destination.filename().string()) != name) continue;
      if (!start) start = path_key(moves[i].move->original);
      if (path_key(moves[j].move->destination) != *start) continue;
      if (next.contains(j)) break;  // already carried on by a later fix: the chain cannot fork
      previous[i] = j;
      next[j] = i;
      break;
    }
  }

  // The first Move of each story that touches the file, newest story first.
  std::set<std::size_t> starts;
  for (std::size_t i = 0; i < moves.size(); ++i) {
    if (!lookup.matches(moves[i].move->original) && !lookup.matches(moves[i].move->destination)) continue;
    std::size_t start = i;
    while (previous[start]) start = *previous[start];
    starts.insert(start);
  }
  std::vector<FileStory> stories;
  for (auto it = starts.rbegin(); it != starts.rend(); ++it) {
    FileStory& story = stories.emplace_back();
    for (std::optional<std::size_t> at = *it; at;) {
      const Step& step = moves[*at];
      story.push_back({step.run->id, step.run->kind, step.run->started_at, *step.move});
      const auto found = next.find(*at);
      at = found == next.end() ? std::nullopt : std::optional<std::size_t>(found->second);
    }
  }
  return stories;
}

std::optional<MoveOfFile> Record::move_that_left_it_here(const Filesystem& filesystem,
                                                         const std::filesystem::path& path,
                                                         const FileState& state) const {
  const std::optional<FolderIdentity> here = filesystem.folder_identity(path.parent_path());
  for (MoveOfFile& m : database_->done_moves_of_file(state.disk, state.inode)) {
    if (!same_file(filesystem.file_state(m.destination), state)) continue;
    if (!here || filesystem.folder_identity(m.destination.parent_path()) != here) continue;
    if (lowercase(m.destination.filename().string()) != lowercase(path.filename().string())) continue;
    return std::move(m);
  }
  return std::nullopt;
}

}  // namespace foldaway
