// The Record: what foldaway has saved, read in glossary words. The database is its private adapter, which turns the
// stored words into Move states, Run kinds and Run states; Skip reasons stay stored as their display words, and the
// only match on that text is here (and in the status query the database runs with these words).
#include "record.hpp"

#include <map>
#include <string>
#include <utility>

#include "planner.hpp"

namespace foldaway {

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

std::optional<Database::Time> Record::backlog_cutoff() const { return database_->backlog_cutoff(); }

std::optional<RunKind> Record::run_kind(std::int64_t run_id) const { return database_->run_kind(run_id); }

std::optional<std::int64_t> Record::latest_undoable_run() const { return database_->latest_undoable_run(); }

}  // namespace foldaway
