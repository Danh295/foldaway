#include "receipt_text.hpp"

#include <algorithm>
#include <string>
#include <utility>

#include "local_time.hpp"
#include "paths.hpp"
#include "printable.hpp"
#include "record.hpp"
#include "review_hint.hpp"
#include "text.hpp"

namespace foldaway {

std::vector<ReceiptLine> receipt_lines(const ReceiptFacts& run, const std::filesystem::path& home, bool full) {
  using Kind = ReceiptLine::Kind;
  std::vector<ReceiptLine> lines;
  const auto add = [&](Kind kind, std::string text) { lines.push_back({kind, std::move(text)}); };

  std::int64_t left = 0;
  for (const SkipCount& s : run.left_alone) left += s.count;

  std::string title = "Run " + std::to_string(run.id) + ", " + std::string(word(run.kind)) + ", " +
                      local_time(run.started_at) + ": moved " + count(run.moved, "file", "files");
  if (left > 0) title += ", left " + count(left, "item", "items") + " alone";
  // Interrupted: recovery found it stopped part way. Running: still going (log reads while a Run works), or stopped
  // and not yet seen by recovery, which the next command that changes files runs.
  if (run.state == RunState::interrupted) {
    title += " (interrupted)";
  } else if (run.state != RunState::finished) {
    title += " (not finished: still going, or stopped part way)";
  }
  add(Kind::plain, title);
  if (run.undid) add(Kind::put_back, "  Undid Run " + std::to_string(*run.undid));

  for (const ReceiptFacts::Group& g : run.groups) {
    add(Kind::plain, "  Rule \"" + printable(g.rule_name) + "\", " +
                         count(static_cast<std::int64_t>(g.moves.size()), "file", "files") + " to " +
                         display_path(g.folder, home) + ":");
    const std::size_t shown = full ? g.moves.size() : std::min(g.moves.size(), kReceiptNamesShown);
    for (std::size_t i = 0; i < shown; ++i) {
      const MoveRecord& m = g.moves[i];
      std::string text = "    ";
      if (full) {
        text += display_path(m.original, home) + " -> " + display_path(m.destination, home);
      } else if (m.original.filename() == m.destination.filename()) {
        text += printable(m.original.filename().string());
      } else {
        text += printable(m.original.filename().string()) + " -> " + printable(m.destination.filename().string());
      }
      const bool undone = m.state == MoveState::undone;
      if (undone) {
        text += m.put_back_by ? " (put back by Run " + std::to_string(*m.put_back_by) + ")" : " (put back by undo)";
      }
      add(undone || run.kind == RunKind::undo ? Kind::put_back : Kind::moved, text);
    }
    if (shown < g.moves.size()) add(Kind::plain, "    +" + std::to_string(g.moves.size() - shown) + " more");
  }
  if (run.unfinished > 0) {
    add(Kind::plain, "  Not settled yet: " + count(run.unfinished, "file", "files") +
                         " planned but not recorded as moved");
  }
  if (!run.left_alone.empty()) {
    // An interrupted Run is settled: nothing more will be added to what it left alone.
    add(Kind::left_alone, run.state == RunState::running ? "  Left alone so far:" : "  Left alone:");
    for (const SkipCount& s : run.left_alone) {
      std::string text = "    " + printable(s.reason) + ": " + std::to_string(s.count) + " (";
      for (std::size_t i = 0; i < s.examples.size(); ++i) text += (i ? ", " : "") + printable(s.examples[i]);
      if (static_cast<std::int64_t>(s.examples.size()) < s.count) {
        text += ", +" + std::to_string(s.count - static_cast<std::int64_t>(s.examples.size())) + " more";
      }
      add(Kind::left_alone, text + ")");
    }
  }
  if (!run.needs_review.empty()) {
    add(Kind::needs_review, "  Needs review: " +
                                count(static_cast<std::int64_t>(run.needs_review.size()), "file", "files") +
                                " whose move may or may not have happened");
    for (const MoveRecord& m : run.needs_review) {
      add(Kind::needs_review, "    " + display_path(m.original, home) + " -> " + display_path(m.destination, home) +
                                  ": " + printable(m.reason) + "; " + review_resolve_hint(m.id));
    }
  }
  if (run.resolved > 0) add(Kind::plain, "  Resolved after review: " + count(run.resolved, "file", "files"));
  if (run.put_back > 0) add(Kind::put_back, "  Put back by undo: " + count(run.put_back, "file", "files"));
  if (run.undoable) add(Kind::plain, "  Undo: foldaway undo --run " + std::to_string(run.id));
  return lines;
}

void print_receipt(const ReceiptFacts& run, const std::filesystem::path& home, bool full, std::ostream& out) {
  for (const ReceiptLine& line : receipt_lines(run, home, full)) out << line.text << "\n";
}

}  // namespace foldaway
