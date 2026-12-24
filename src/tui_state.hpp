#pragma once
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <ftxui/component/event.hpp>
#include <optional>
#include <string>
#include <vector>

#include "receipt_text.hpp"
#include "tui_refresh.hpp"

namespace foldaway::tui {

inline constexpr std::chrono::seconds kRefreshEvery{30};

enum class View { home, receipts };
enum class Pane { list, detail };

// What the shell must start after giving the State a key or a tick.
enum class Start { nothing, refresh, quit };

// Everything the TUI knows: the view, what is chosen, and the latest reports. It draws nothing, starts nothing and
// reads no clock: each call is told the time.
class State {
 public:
  explicit State(std::filesystem::path home) : home_(std::move(home)) {}

  Start key(const ftxui::Event& key, Time now);
  // Call about once a second, and once at the start: asks for a refresh when none is at work and one is due.
  Start tick(Time now);
  // The refresh asked for has ended. When it failed, the last good reports stay.
  void refreshed(RefreshResult result);

  const std::filesystem::path& home() const { return home_; }
  View view() const { return view_; }
  Pane pane() const { return pane_; }
  bool refreshing() const { return refreshing_; }
  // The latest good reports, and when the refresh that read them began.
  const std::optional<Reports>& reports() const { return reports_; }
  Time reports_at() const { return reports_at_; }
  // Why the last refresh failed, raw; empty when it did not.
  const std::string& refresh_error() const { return refresh_error_; }

  // The chosen Receipt's place in the list, or nothing when there are none.
  std::optional<std::size_t> chosen_receipt() const;
  // The lines of Home and of the chosen Receipt, already escaped, and the chosen line in each.
  std::vector<std::string> home_lines() const;
  std::vector<ReceiptLine> receipt() const;
  std::size_t home_line() const { return home_line_; }
  std::size_t receipt_line() const { return receipt_line_; }

 private:
  Start begin_refresh(Time now);
  void move(int by);
  void show(View view);

  std::filesystem::path home_;
  View view_ = View::home;
  Pane pane_ = Pane::list;
  bool refreshing_ = false;
  std::optional<Time> refresh_began_;
  std::optional<Reports> reports_;
  Time reports_at_;
  std::string refresh_error_;
  std::optional<std::int64_t> chosen_run_;  // by the Run's number, so a newer Run never moves the choice
  std::size_t home_line_ = 0;
  std::size_t receipt_line_ = 0;
};

}  // namespace foldaway::tui
