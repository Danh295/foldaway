#include "tui_screens.hpp"

#include <algorithm>
#include <ftxui/screen/string.hpp>
#include <string>
#include <utility>
#include <vector>

#include "local_time.hpp"
#include "printable.hpp"

namespace foldaway::tui {
namespace {

using ftxui::Color;
using ftxui::Element;
using ftxui::Elements;
using ftxui::text;

// The folder's rows that are not its body: the tabs (3), the bottom edge and the keys.
constexpr int kFrameRows = 5;

std::string repeat(const std::string& piece, int times) {
  std::string all;
  for (int i = 0; i < times; ++i) all += piece;
  return all;
}

// The text's characters by column: a character two columns wide is followed by an empty one.
std::vector<std::string> columns_of(const std::string& line) { return ftxui::Utf8ToGlyphs(line); }

std::string joined(const std::vector<std::string>& columns, std::size_t from, std::size_t to) {
  std::string all;
  for (std::size_t i = from; i < to; ++i) all += columns[i];
  return all;
}

// The text cut at the end to fit in width columns, with "…" when some was cut.
std::string cut(const std::string& line, int width) {
  const std::vector<std::string> columns = columns_of(line);
  if (static_cast<int>(columns.size()) <= width) return line;
  if (width < 1) return "";
  std::size_t end = static_cast<std::size_t>(width) - 1;
  if (columns[end].empty()) --end;  // never half of a wide character
  return joined(columns, 0, end) + "…";
}

// A line folded to rows of at most width columns, at a space where it can be; the rows after the first start two
// columns further in than the line does.
std::vector<std::string> fold_line(const std::string& line, int width) {
  const std::vector<std::string> columns = columns_of(line);
  std::size_t indent = 0;
  while (indent < columns.size() && columns[indent] == " ") ++indent;
  const std::size_t hanging = indent + 2;
  // Too narrow to fold with room for a wide character: the end is cut instead.
  if (width < static_cast<int>(hanging) + 2) return {cut(line, width)};

  std::vector<std::string> rows;
  std::size_t from = 0;
  std::size_t room = static_cast<std::size_t>(width);
  while (columns.size() - from > room) {
    std::size_t end = from + room;
    std::size_t space = end;
    const std::size_t first_word = from + (rows.empty() ? indent : 0);
    while (space > first_word && columns[space] != " ") --space;
    if (space > first_word) {
      end = space;
    } else if (columns[end].empty()) {
      --end;
    }
    rows.push_back(std::string(rows.empty() ? 0 : hanging, ' ') + joined(columns, from, end));
    from = columns[end] == " " ? end + 1 : end;
    room = static_cast<std::size_t>(width) - hanging;
  }
  rows.push_back(std::string(rows.empty() ? 0 : hanging, ' ') + joined(columns, from, columns.size()));
  return rows;
}

// How a chosen line looks: marked "▸" always, so it is seen with no colour, and filled in the pane the keys act on.
Element line_element(const std::string& line, int width, bool chosen, bool focused, Color colour, const Palette& p) {
  Elements rows;
  for (const std::string& row : fold_line(line, width - 2)) {
    rows.push_back(text((chosen && rows.empty() ? "▸ " : "  ") + row));
  }
  Element element = ftxui::vbox(std::move(rows));
  if (!chosen) return element | ftxui::color(colour);
  element = focused ? element | ftxui::color(p.ink) | ftxui::bgcolor(p.folder) : element | ftxui::color(colour);
  return element | ftxui::bold | ftxui::focus;
}

// Lines in an area that scrolls to keep the chosen one in sight.
Element scrolling(Elements lines) {
  return ftxui::vbox(std::move(lines)) | ftxui::vscroll_indicator | ftxui::yframe | ftxui::flex;
}

Element pane(Elements lines, bool focused, const Palette& p) {
  return scrolling(std::move(lines)) |
         (focused ? ftxui::borderStyled(ftxui::HEAVY, p.folder) : ftxui::borderStyled(ftxui::LIGHT, p.border));
}

Color colour_of(ReceiptLine::Kind kind, const Palette& p) {
  switch (kind) {
    case ReceiptLine::Kind::moved: return p.moved;
    case ReceiptLine::Kind::put_back: return p.put_back;
    case ReceiptLine::Kind::left_alone: return p.small_detail;
    case ReceiptLine::Kind::needs_review: return p.needs_you;
    case ReceiptLine::Kind::plain: break;
  }
  return Color::Default;
}

// A Run in the list: its mark and colour, and one line saying the same in words.
struct RunRow {
  std::string line;
  Color colour;
};

RunRow run_row(const ReceiptFacts& run, const Palette& p) {
  std::string line = "Run " + std::to_string(run.id) + "  " + std::string(word(run.kind)) + "  " +
                     local_time(run.started_at) + "  moved " + std::to_string(run.moved);
  if (run.undid) line += ", undid Run " + std::to_string(*run.undid);
  if (run.put_back > 0) line += ", " + std::to_string(run.put_back) + " put back";
  if (!run.needs_review.empty()) line += ", " + std::to_string(run.needs_review.size()) + " needs review";
  if (run.state == RunState::interrupted) line += ", interrupted";
  if (run.state == RunState::running) line += ", not finished";

  if (!run.needs_review.empty()) return {"! " + line, p.needs_you};
  if (run.kind == RunKind::undo || (run.moved > 0 && run.put_back == run.moved)) return {"↩ " + line, p.put_back};
  if (run.state == RunState::running) return {"○ " + line, p.coming_up};
  return {"● " + line, p.moved};
}

Element home(const State& state, int width, const Palette& p) {
  Elements lines;
  for (const std::string& line : state.home_lines()) {
    lines.push_back(line_element(line, width - 1, lines.size() == state.home_line(), true, Color::Default, p));
  }
  return scrolling(std::move(lines));
}

Element receipts(const State& state, int width, int height, const Palette& p) {
  const std::vector<ReceiptFacts>& all = state.reports()->log.receipts;
  if (all.empty()) return text(cut("  No Receipts yet: no Run has moved a file.", width));

  const bool in_list = state.pane() == Pane::list;
  const int inside = width - 3;  // the pane's border, and its scroll mark
  const std::size_t chosen = state.chosen_receipt().value_or(0);
  Elements runs;
  for (const ReceiptFacts& run : all) {
    const RunRow row = run_row(run, p);
    runs.push_back(line_element(row.line, inside, runs.size() == chosen, in_list, row.colour, p));
  }
  Elements lines;
  for (const ReceiptLine& line : state.receipt()) {
    lines.push_back(line_element(line.text, inside, !in_list && lines.size() == state.receipt_line(), true,
                                 colour_of(line.kind, p), p));
  }
  const int list_height = std::max(5, height * 3 / 10);
  return ftxui::vbox({pane(std::move(runs), in_list, p) | ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, list_height),
                      pane(std::move(lines), !in_list, p) | ftxui::flex});
}

// Plain words in place of a tab's contents.
Element message(const std::vector<std::string>& lines, int width, Color colour) {
  Elements rows{text("")};
  for (const std::string& line : lines) {
    for (const std::string& row : fold_line(line, width - 2)) rows.push_back(text("  " + row) | ftxui::color(colour));
  }
  return ftxui::vbox(std::move(rows));
}

Element body(const State& state, int width, int height, const Palette& p) {
  if (!state.reports()) {
    if (state.refresh_error().empty()) return message({"Reading what foldaway has saved..."}, width, Color::Default);
    return message({"! foldaway's Record cannot be read: " + printable(state.refresh_error())}, width, p.needs_you);
  }
  if (!state.reports()->status.has_record) {
    return message({"foldaway is not set up yet.", "Run \"foldaway start\" in a terminal to set it up."}, width,
                   Color::Default);
  }
  return state.view() == View::home ? home(state, width, p) : receipts(state, width, height, p);
}

// The two tabs and the folder's top edge, which is open under the tab shown.
Element tabs(View view, int width, const Palette& p) {
  const std::vector<std::pair<View, std::string>> all{{View::home, " 1 Home "}, {View::receipts, " 2 Receipts "}};
  std::string tops;
  std::string edge;
  Elements names;
  for (const auto& [tab, name] : all) {
    const int inside = ftxui::string_width(name);
    const bool first = names.empty();
    const bool open = tab == view;
    tops += (first ? "╭" : " ╭") + repeat("─", inside) + "╮";
    names.push_back(text(first ? "│" : " │") | ftxui::color(p.folder));
    names.push_back(open ? text(name) | ftxui::bold | ftxui::color(p.folder) : text(name));
    names.push_back(text("│") | ftxui::color(p.folder));
    if (open) {
      edge += (first ? "│" : "─╯") + repeat(" ", inside) + "╰";
    } else {
      edge += (first ? "├" : "─┴") + repeat("─", inside) + "┴";
    }
  }
  edge += repeat("─", width - ftxui::string_width(edge) - 1) + "╮";
  return ftxui::vbox({text(tops) | ftxui::color(p.folder), ftxui::hbox(std::move(names)),
                      text(edge) | ftxui::color(p.folder)});
}

std::string ago(Time then, Time now) {
  const auto seconds = std::max<long long>(0, std::chrono::duration_cast<std::chrono::seconds>(now - then).count());
  if (seconds < 60) return std::to_string(seconds) + " s ago";
  if (seconds < 60 * 60) return std::to_string(seconds / 60) + " min ago";
  return std::to_string(seconds / (60 * 60)) + " h ago";
}

// The folder's bottom edge, holding how old the data is, or the warning that it could not be refreshed.
Element bottom_edge(const State& state, int width, Time now, const Palette& p) {
  const bool failed = !state.refresh_error().empty();
  std::string said;
  if (failed && state.reports()) {
    said = "! data from " + ago(state.reports_at(), now) + ", refreshing failed: " + printable(state.refresh_error());
  } else if (failed) {
    said = "! refreshing failed";
  } else if (state.reports()) {
    said = "refreshed " + ago(state.reports_at(), now);
  }
  if (state.refreshing()) said = (said.empty() ? "" : cut(said, width - 20) + ", ") + "refreshing";
  said = " " + cut(said, width - 6) + " ";
  const Color colour = failed ? p.needs_you : p.small_detail;
  return ftxui::hbox({text("╰─") | ftxui::color(p.folder), text(said) | ftxui::color(colour),
                      text(repeat("─", width - 3 - ftxui::string_width(said)) + "╯") | ftxui::color(p.folder)});
}

// The keys that work now, each with what it does.
Element keys(const State& state, const Palette& p) {
  std::vector<std::pair<std::string, std::string>> all;
  if (state.reports() && state.reports()->status.has_record) {
    if (state.view() == View::home) {
      all.push_back({"↑↓", "line"});
    } else if (state.chosen_receipt()) {
      if (state.pane() == Pane::list) {
        all.push_back({"↑↓", "Run"});
        all.push_back({"→", "read the Receipt"});
      } else {
        all.push_back({"↑↓", "line"});
        all.push_back({"← Esc", "back to the Runs"});
      }
    }
  }
  all.insert(all.end(), {{"Tab 1 2", "view"}, {"r", "refresh"}, {"q", "quit"}});
  Elements shown;
  for (const auto& [key, does] : all) {
    shown.push_back(text(" " + key) | ftxui::bold | ftxui::color(p.folder));
    shown.push_back(text(" " + does + " "));
  }
  return ftxui::hbox(std::move(shown));
}

}  // namespace

Palette stationery_dark() {
  return {.folder = Color::RGB(0xF0, 0xB4, 0x5A),
          .ink = Color::RGB(0x26, 0x1E, 0x16),
          .moved = Color::RGB(0x8F, 0xB8, 0x80),
          .coming_up = Color::RGB(0x7C, 0xA2, 0xCC),
          .needs_you = Color::RGB(0xE8, 0x6C, 0x5E),
          .put_back = Color::RGB(0xB8, 0x98, 0xD4),
          .small_detail = Color::RGB(0x9A, 0x95, 0x8C),
          .border = Color::RGB(0x4E, 0x4A, 0x44)};
}

Element draw(const State& state, int width, int height, Time now) {
  const Palette p = stationery_dark();
  const auto side = [&] { return ftxui::separatorCharacter("│") | ftxui::color(p.folder); };
  const int body_height = std::max(0, height - kFrameRows);
  const Element inside = body(state, width - 2, body_height, p) | ftxui::flex;
  return ftxui::vbox({tabs(state.view(), width, p), ftxui::hbox({side(), inside, side()}) | ftxui::flex,
                      bottom_edge(state, width, now, p), keys(state, p)});
}

}  // namespace foldaway::tui
