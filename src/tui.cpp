#include "tui.hpp"

#include <chrono>
#include <ftxui/component/app.hpp>
#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/loop.hpp>
#include <future>
#include <string>
#include <thread>

#include "clock.hpp"
#include "service_check.hpp"
#include "tui_refresh.hpp"
#include "tui_screens.hpp"
#include "tui_state.hpp"

namespace foldaway::tui {

int run(const std::filesystem::path& home, const Hooks& hooks) {
  using namespace std::chrono_literals;
  using Steady = std::chrono::steady_clock;

  const SystemClock clock;
  const std::string launchctl = hooks.launchctl.value_or(kLaunchctlProgram);
  State state(home);
  ftxui::App app = ftxui::App::Fullscreen();
  app.TrackMouse(false);        // nothing to click yet, so the terminal's own text selection keeps working
  app.ForceHandleCtrlC(false);  // Ctrl-C is a key like q: the State decides

  // The one refresh at work. Only this thread touches the State; the other one only returns its result. Declared
  // before the loop, so on quitting the terminal is given back first and then a refresh still at work is waited for.
  std::future<RefreshResult> refresh_at_work;
  const auto start = [&](Start what) {
    if (what == Start::quit) app.Exit();
    if (what == Start::refresh) {
      refresh_at_work = std::async(std::launch::async, [home, launchctl] { return refresh(home, launchctl); });
    }
  };

  const ftxui::Component screen = ftxui::Renderer([&] {
    const ftxui::Dimensions window = ftxui::Terminal::Size();
    return draw(state, window.dimx, window.dimy, clock.now());
  });
  const ftxui::Component root = ftxui::CatchEvent(screen, [&](const ftxui::Event& event) {
    if (event == ftxui::Event::Custom || event == ftxui::Event::CtrlZ) return false;
    start(state.key(event, clock.now()));
    return true;
  });

  ftxui::Loop loop(&app, root);
  Steady::time_point next_tick = Steady::now();
  while (!loop.HasQuitted()) {
    if (refresh_at_work.valid() && refresh_at_work.wait_for(0s) == std::future_status::ready) {
      state.refreshed(refresh_at_work.get());
      app.PostEvent(ftxui::Event::Custom);  // draws again
    }
    if (Steady::now() >= next_tick) {
      next_tick = Steady::now() + 1s;
      start(state.tick(clock.now()));
      app.PostEvent(ftxui::Event::Custom);
    }
    loop.RunOnce();
    std::this_thread::sleep_for(16ms);
  }
  return 0;
}

}  // namespace foldaway::tui
