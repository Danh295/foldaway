#include "tui_state.hpp"

#include <algorithm>
#include <sstream>
#include <utility>

#include "looking_text.hpp"

namespace foldaway::tui {
namespace {

using ftxui::Event;

bool is(const Event& key, const char* letter) { return key == Event::Character(letter); }

// The place one step up (by is negative) or down from at, in a list of this size.
std::size_t step(std::size_t at, int by, std::size_t size) {
  if (size == 0) return 0;
  if (by < 0) return at == 0 ? 0 : at - 1;
  return std::min(at + 1, size - 1);
}

// Where the chosen line is after a refresh: the line with the same words, or, when it is gone, the same place.
std::size_t same_line(const std::vector<std::string>& before, std::size_t at, const std::vector<std::string>& after) {
  if (after.empty()) return 0;
  const std::size_t place = std::min(at, after.size() - 1);
  if (at >= before.size() || after[place] == before[at]) return place;
  const auto found = std::ranges::find(after, before[at]);
  return found == after.end() ? place : static_cast<std::size_t>(found - after.begin());
}

std::vector<std::string> words_of(const std::vector<ReceiptLine>& lines) {
  std::vector<std::string> words;
  for (const ReceiptLine& line : lines) words.push_back(line.text);
  return words;
}

}  // namespace

Start State::begin_refresh(Time now) {
  if (refreshing_) return Start::nothing;
  refreshing_ = true;
  refresh_began_ = now;
  return Start::refresh;
}

Start State::tick(Time now) {
  // A clock set back counts as due too, or the next refresh could be hours away.
  const bool due = !refresh_began_ || now < *refresh_began_ || now - *refresh_began_ >= kRefreshEvery;
  return due ? begin_refresh(now) : Start::nothing;
}

void State::refreshed(RefreshResult result) {
  refreshing_ = false;
  refresh_error_ = std::move(result.error);
  if (!result.reports) return;
  const std::size_t was_at = chosen_receipt().value_or(0);
  const std::vector<std::string> home_before = home_lines();
  const std::vector<std::string> receipt_before = words_of(receipt());
  reports_ = std::move(result.reports);
  reports_at_ = refresh_began_.value_or(Time{});

  home_line_ = same_line(home_before, home_line_, home_lines());
  const std::vector<ReceiptFacts>& receipts = reports_->log.receipts;
  if (receipts.empty()) {
    chosen_run_.reset();
    pane_ = Pane::list;
  } else if (!chosen_receipt()) {
    // The first Receipts, or the chosen Run has none any more: the one now in its place.
    chosen_run_ = receipts[std::min(was_at, receipts.size() - 1)].id;
    receipt_line_ = 0;
  } else {
    receipt_line_ = same_line(receipt_before, receipt_line_, words_of(receipt()));
  }
}

std::optional<std::size_t> State::chosen_receipt() const {
  if (!reports_ || !chosen_run_) return std::nullopt;
  const std::vector<ReceiptFacts>& receipts = reports_->log.receipts;
  const auto it = std::ranges::find(receipts, *chosen_run_, &ReceiptFacts::id);
  if (it == receipts.end()) return std::nullopt;
  return static_cast<std::size_t>(it - receipts.begin());
}

std::vector<std::string> State::home_lines() const {
  std::vector<std::string> lines;
  if (!reports_) return lines;
  std::stringstream text;
  print_status(reports_->status, home_, text);
  for (std::string line; std::getline(text, line);) lines.push_back(line);
  return lines;
}

std::vector<ReceiptLine> State::receipt() const {
  const std::optional<std::size_t> chosen = chosen_receipt();
  if (!chosen) return {};
  return receipt_lines(reports_->log.receipts[*chosen], home_, true);
}

void State::show(View view) {
  view_ = view;
  pane_ = Pane::list;
}

void State::move(int by) {
  if (view_ == View::home) {
    home_line_ = step(home_line_, by, home_lines().size());
  } else if (pane_ == Pane::detail) {
    receipt_line_ = step(receipt_line_, by, receipt().size());
  } else if (const std::optional<std::size_t> chosen = chosen_receipt()) {
    const std::vector<ReceiptFacts>& receipts = reports_->log.receipts;
    const std::size_t next = step(*chosen, by, receipts.size());
    if (next == *chosen) return;
    chosen_run_ = receipts[next].id;
    receipt_line_ = 0;
  }
}

Start State::key(const Event& key, Time now) {
  if (is(key, "q") || key == Event::CtrlC) return Start::quit;
  if (is(key, "r")) return begin_refresh(now);
  if (is(key, "1")) show(View::home);
  if (is(key, "2")) show(View::receipts);
  // With two tabs, the next one and the one before are the same.
  if (key == Event::Tab || key == Event::TabReverse) show(view_ == View::home ? View::receipts : View::home);
  if (key == Event::ArrowUp || is(key, "k")) move(-1);
  if (key == Event::ArrowDown || is(key, "j")) move(1);
  if (key == Event::ArrowRight || is(key, "l") || key == Event::Return) {
    if (view_ == View::receipts && chosen_receipt()) pane_ = Pane::detail;
  }
  if (key == Event::ArrowLeft || is(key, "h") || key == Event::Escape) pane_ = Pane::list;
  return Start::nothing;
}

}  // namespace foldaway::tui
