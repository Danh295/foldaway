#include "receipt.hpp"

#include <algorithm>
#include <ctime>
#include <map>
#include <string>
#include <utility>

#include "paths.hpp"
#include "printable.hpp"
#include "review_command.hpp"

namespace foldaway {
namespace {

// "1 file", "2 files".
std::string count(std::int64_t n, const char* one, const char* many) {
  return std::to_string(n) + " " + (n == 1 ? one : many);
}

// The local date and time to the minute, such as "2026-11-27 14:03".
std::string local_time(std::chrono::system_clock::time_point at) {
  const std::time_t seconds = std::chrono::system_clock::to_time_t(at);
  std::tm parts{};
  localtime_r(&seconds, &parts);
  char text[32];
  std::strftime(text, sizeof text, "%Y-%m-%d %H:%M", &parts);
  return text;
}

// Adds one item left alone to its reason's tally.
void add(std::vector<SkipCount>& counts, std::map<std::string, std::size_t>& index, const std::string& words,
         const std::string& name, const std::string& detail) {
  auto [it, added] = index.try_emplace(words, counts.size());
  if (added) counts.push_back({.reason = words, .count = 0, .examples = {}});
  SkipCount& skip = counts[it->second];
  ++skip.count;
  if (skip.examples.size() < SkipCount::kExamples) {
    std::string example = name;
    if (!detail.empty()) example += " (" + detail + ")";
    skip.examples.push_back(std::move(example));
  }
}

}  // namespace

std::vector<SkipCount> skip_counts(const Plan& plan, const RunOutcome& outcome) {
  std::map<const Decision*, const MoveOutcome*> by_decision;
  for (const MoveOutcome& m : outcome.moves) by_decision[m.decision] = &m;
  std::vector<SkipCount> counts;
  std::map<std::string, std::size_t> index;
  for (const Decision& d : plan.decisions) {
    if (d.skip) {
      add(counts, index, describe(*d.skip), d.source.filename().string(), d.detail);
      continue;
    }
    const auto it = by_decision.find(&d);
    if (it != by_decision.end() && it->second->skip) {
      add(counts, index, describe(*it->second->skip), d.source.filename().string(), it->second->detail);
    }
  }
  return counts;
}

void print_receipt(const RunRecord& run, const std::filesystem::path& home, bool full, std::ostream& out) {
  // Done Moves grouped by Rule and destination folder, groups in the order their first Move was planned.
  struct Group {
    std::string rule_name;
    std::filesystem::path folder;
    std::vector<const MoveRecord*> moves;
  };
  std::vector<Group> groups;
  std::map<std::pair<std::string, std::filesystem::path>, std::size_t> index;
  std::int64_t moved = 0;
  std::int64_t unsettled = 0;
  std::int64_t undone = 0;  // moved, then put back by an undo: still listed, so the history stays whole
  std::vector<const MoveRecord*> review;
  std::int64_t resolved = 0;  // needed review, and a person marked it resolved (`review resolve`)
  for (const MoveRecord& m : run.moves) {
    if (m.state == "planned") ++unsettled;
    if (m.state == "undone") ++undone;
    if (m.state == "needs_review") {
      if (m.resolved) {
        ++resolved;
      } else {
        review.push_back(&m);
      }
    }
    if (m.state != "done" && m.state != "undone") continue;
    ++moved;
    const std::filesystem::path folder = m.destination.parent_path();
    auto [it, added] = index.try_emplace({m.rule_name, folder}, groups.size());
    if (added) groups.push_back({m.rule_name, folder, {}});
    groups[it->second].moves.push_back(&m);
  }
  // A finished Run saved what it left alone as it finished. An unfinished one has saved only its refused Moves so
  // far, each with its reason ("words (detail)"), which are shown instead.
  const bool finished = run.state == "finished";
  std::vector<SkipCount> skips = run.skips;
  if (!finished) {
    std::map<std::string, std::size_t> by_reason;
    for (const MoveRecord& m : run.moves) {
      if (m.state != "failed") continue;
      const std::size_t split = m.reason.find(" (");
      const std::string words = m.reason.substr(0, split);
      const bool bracketed = split != std::string::npos && m.reason.ends_with(")");
      const std::string detail = bracketed ? m.reason.substr(split + 2, m.reason.size() - split - 3) : "";
      add(skips, by_reason, words, m.original.filename().string(), detail);
    }
  }
  std::int64_t left = 0;
  for (const SkipCount& s : skips) left += s.count;

  out << "Run " << run.id << ", " << run.kind << ", " << local_time(run.started_at) << ": moved "
      << count(moved, "file", "files");
  if (left > 0) out << ", left " << count(left, "item", "items") << " alone";
  // Interrupted: recovery found it stopped part way. Running: still going (log reads while a Run works), or stopped
  // and not yet seen by recovery, which the next command that changes files runs.
  if (run.state == "interrupted") {
    out << " (interrupted)";
  } else if (!finished) {
    out << " (not finished: still going, or stopped part way)";
  }
  out << "\n";
  if (run.undid) out << "  Undid Run " << *run.undid << "\n";

  for (const Group& g : groups) {
    out << "  Rule \"" << printable(g.rule_name) << "\", " << count(static_cast<std::int64_t>(g.moves.size()), "file", "files")
        << " to " << display_path(g.folder, home) << ":\n";
    const std::size_t shown = full ? g.moves.size() : std::min(g.moves.size(), kReceiptNamesShown);
    for (std::size_t i = 0; i < shown; ++i) {
      const MoveRecord& m = *g.moves[i];
      if (full) {
        out << "    " << display_path(m.original, home) << " -> " << display_path(m.destination, home);
      } else if (m.original.filename() == m.destination.filename()) {
        out << "    " << printable(m.original.filename().string());
      } else {
        out << "    " << printable(m.original.filename().string()) << " -> "
            << printable(m.destination.filename().string());
      }
      if (m.state == "undone") {
        out << (m.put_back_by ? " (put back by Run " + std::to_string(*m.put_back_by) + ")" : " (put back by undo)");
      }
      out << "\n";
    }
    if (shown < g.moves.size()) out << "    +" << (g.moves.size() - shown) << " more\n";
  }
  if (unsettled > 0) {
    out << "  Not settled yet: " << count(unsettled, "file", "files")
        << " planned but not recorded as moved\n";
  }
  if (!skips.empty()) {
    // An interrupted Run is settled: nothing more will be added to what it left alone.
    out << (run.state == "running" ? "  Left alone so far:\n" : "  Left alone:\n");
    for (const SkipCount& s : skips) {
      out << "    " << printable(s.reason) << ": " << s.count << " (";
      for (std::size_t i = 0; i < s.examples.size(); ++i) out << (i ? ", " : "") << printable(s.examples[i]);
      if (static_cast<std::int64_t>(s.examples.size()) < s.count) {
        out << ", +" << (s.count - static_cast<std::int64_t>(s.examples.size())) << " more";
      }
      out << ")\n";
    }
  }
  if (!review.empty()) {
    out << "  Needs review: " << count(static_cast<std::int64_t>(review.size()), "file", "files")
        << " whose move may or may not have happened\n";
    for (const MoveRecord* m : review) {
      out << "    " << display_path(m->original, home) << " -> " << display_path(m->destination, home) << ": "
          << printable(m->reason) << "; " << review_resolve_hint(m->id) << "\n";
    }
  }
  if (resolved > 0) out << "  Resolved after review: " << count(resolved, "file", "files") << "\n";
  if (undone > 0) out << "  Put back by undo: " << count(undone, "file", "files") << "\n";
  // An undo Run cannot itself be undone, so it never offers the command.
  // Offered only while some file is still where this Run put it.
  if (moved > undone && run.kind != "undo") out << "  Undo: foldaway undo --run " << run.id << "\n";
}

}  // namespace foldaway
