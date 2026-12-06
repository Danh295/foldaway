// The Record: what foldaway has saved, read in glossary words. The database is its private adapter, which turns the
// stored words into Move states, Run kinds and Run states; Skip reasons stay stored as their display words, and the
// only match on that text is here (and in the status query the database runs with these words).
#include "record.hpp"

#include <utility>

#include "planner.hpp"

namespace foldaway {

bool is_move_failure(const std::string& reason) {
  const std::string words = describe(SkipReason::move_failed);
  return reason == words || reason.starts_with(words + " (");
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
