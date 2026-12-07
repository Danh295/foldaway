#include "receipt.hpp"

#include <algorithm>
#include <map>

#include "local_time.hpp"
#include "paths.hpp"
#include "printable.hpp"
#include "record.hpp"
#include "review_command.hpp"
#include "text.hpp"

namespace foldaway {
std::vector<SkipCount> skip_counts(const Plan& plan, const RunOutcome& outcome) {
  std::map<const Decision*, const MoveOutcome*> by_decision;
  for (const MoveOutcome& m : outcome.moves) by_decision[m.decision] = &m;
  SkipTally tally;
  for (const Decision& d : plan.decisions) {
    if (d.skip) {
      tally.add(describe(*d.skip), d.source.filename().string(), d.detail);
      continue;
    }
    const auto it = by_decision.find(&d);
    if (it != by_decision.end() && it->second->skip) {
      tally.add(describe(*it->second->skip), d.source.filename().string(), it->second->detail);
    }
  }
  return tally.take();
}

void print_receipt(const ReceiptFacts& run, const std::filesystem::path& home, bool full, std::ostream& out) {
  std::int64_t left = 0;
  for (const SkipCount& s : run.left_alone) left += s.count;

  out << "Run " << run.id << ", " << word(run.kind) << ", " << local_time(run.started_at) << ": moved "
      << count(run.moved, "file", "files");
  if (left > 0) out << ", left " << count(left, "item", "items") << " alone";
  // Interrupted: recovery found it stopped part way. Running: still going (log reads while a Run works), or stopped
  // and not yet seen by recovery, which the next command that changes files runs.
  if (run.state == RunState::interrupted) {
    out << " (interrupted)";
  } else if (run.state != RunState::finished) {
    out << " (not finished: still going, or stopped part way)";
  }
  out << "\n";
  if (run.undid) out << "  Undid Run " << *run.undid << "\n";

  for (const ReceiptFacts::Group& g : run.groups) {
    out << "  Rule \"" << printable(g.rule_name) << "\", " << count(static_cast<std::int64_t>(g.moves.size()), "file", "files")
        << " to " << display_path(g.folder, home) << ":\n";
    const std::size_t shown = full ? g.moves.size() : std::min(g.moves.size(), kReceiptNamesShown);
    for (std::size_t i = 0; i < shown; ++i) {
      const MoveRecord& m = g.moves[i];
      if (full) {
        out << "    " << display_path(m.original, home) << " -> " << display_path(m.destination, home);
      } else if (m.original.filename() == m.destination.filename()) {
        out << "    " << printable(m.original.filename().string());
      } else {
        out << "    " << printable(m.original.filename().string()) << " -> "
            << printable(m.destination.filename().string());
      }
      if (m.state == MoveState::undone) {
        out << (m.put_back_by ? " (put back by Run " + std::to_string(*m.put_back_by) + ")" : " (put back by undo)");
      }
      out << "\n";
    }
    if (shown < g.moves.size()) out << "    +" << (g.moves.size() - shown) << " more\n";
  }
  if (run.unfinished > 0) {
    out << "  Not settled yet: " << count(run.unfinished, "file", "files")
        << " planned but not recorded as moved\n";
  }
  if (!run.left_alone.empty()) {
    // An interrupted Run is settled: nothing more will be added to what it left alone.
    out << (run.state == RunState::running ? "  Left alone so far:\n" : "  Left alone:\n");
    for (const SkipCount& s : run.left_alone) {
      out << "    " << printable(s.reason) << ": " << s.count << " (";
      for (std::size_t i = 0; i < s.examples.size(); ++i) out << (i ? ", " : "") << printable(s.examples[i]);
      if (static_cast<std::int64_t>(s.examples.size()) < s.count) {
        out << ", +" << (s.count - static_cast<std::int64_t>(s.examples.size())) << " more";
      }
      out << ")\n";
    }
  }
  if (!run.needs_review.empty()) {
    out << "  Needs review: " << count(static_cast<std::int64_t>(run.needs_review.size()), "file", "files")
        << " whose move may or may not have happened\n";
    for (const MoveRecord& m : run.needs_review) {
      out << "    " << display_path(m.original, home) << " -> " << display_path(m.destination, home) << ": "
          << printable(m.reason) << "; " << review_resolve_hint(m.id) << "\n";
    }
  }
  if (run.resolved > 0) out << "  Resolved after review: " << count(run.resolved, "file", "files") << "\n";
  if (run.put_back > 0) out << "  Put back by undo: " << count(run.put_back, "file", "files") << "\n";
  if (run.undoable) out << "  Undo: foldaway undo --run " << run.id << "\n";
}

}  // namespace foldaway
