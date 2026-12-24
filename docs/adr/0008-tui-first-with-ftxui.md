# Build the TUI first, in FTXUI, opened by bare `foldaway`; choose the GUI route after it

On 2026-12-07 the user settled how the TUI and GUI from [ADR 0007](0007-tui-and-gui-before-outside-users.md) get built
on the reshaped core (`.scratch/foldaway/spec-core-reshape.md`). The TUI comes first because it calls the command
groups (Looking, Tidying, Record edits) directly in C++, needs no new back end, and will show any gaps in the reports
before the GUI has to commit to a format. The user keeps using 0.1.1 day to day meanwhile; what annoys them becomes a
ticket.

## Decisions

- **Library: FTXUI** (MIT, v7.0.3 at the time), fetched at a pinned revision with CMake FetchContent like the other
  dependencies, and linked into the one `foldaway` binary. No Homebrew dependency is added.
- **Scope: everything the CLI does, `start` included.** Views: status, Receipts, `why`, Unsorted files, the dry run,
  Learned rules and the rules check. Actions: run now, undo (any Run), `fix`, `review resolve`, Learned rules on/off
  and setup.
- **Entry point: bare `foldaway`** opens the TUI, but only when standard input and standard output are both terminals.
  Otherwise, and with `--help`, it prints help as today, so piped, launchd and test runs are unchanged.
- **First open before setup** shows a setup screen: `start`'s summary and the Backlog question, asked in a dialog while
  the locked Session stays open, as the CLI does. A welcome screen comes first and makes nothing; leaving the question
  saves No (2026-12-24). It ends by showing `brew services start foldaway`; foldaway still
  never edits launchd.
- **Refresh:** a new unlocked Session after each action, on a key, and on a 30-second tick, so a timer Run appears by
  itself. Each action takes a locked Session only for its own length; an idle TUI never holds the Lock.
- **No banner** after a Run started from the TUI, since the screen shows its Receipt (spec story 19). The timer's Runs
  keep theirs.
- **`fix` picks its folder in a folder browser** that opens in the file's current folder, with the Rules' destination
  folders pinned at the top. It picks existing folders only; foldaway makes no folders from the TUI.
- **The rules file stays the only place Rules are written.** The TUI shows the rules check and opens `rules.toml` in
  `$EDITOR` through FTXUI's `App::WithRestoredIO`, then checks it again. With no `$EDITOR` it uses `open -t`, which
  returns at once, so the TUI stays up and checks after each save (2026-12-24).
- **Tests:** screens are pure functions to an FTXUI element, over a small state model (view, selection, open dialog).
  They are tested together at one seam (2026-12-24): keys and reports in, the text of a fixed-size screen out. The
  binary is not driven in a pseudo-terminal. The exact-text CLI tests stay unchanged.
- **Layout** (settled 2026-12-24 with a throwaway prototype, replacing "tabs with a list and a detail pane"): the whole
  app is a manila folder that opens on Home. A big first tab with the name is Home; five small tabs hold Receipts,
  Pending, Unsorted, Learned rules and Rules. Home is a Timeline of Runs, the latest opened up, with widgets beside it.
  Each colour has one meaning. The title lettering is provisional. Details are in `.scratch/foldaway/spec-tui.md`.
- **A held Lock is refused, never queued** (2026-12-24). Run now says a Run is already working and opens its Receipt
  when it ends; undo and `fix` change nothing and are pressed again on fresh data, because the user confirmed what was
  on screen before that Run.
- **The timer's Run saves when it started** (2026-12-24), so the TUI can say about when the next one is. A Run that
  moves nothing saved nothing until now.

## The GUI, decided later

The GUI is a SwiftUI window app first; a menu-bar extra stays a stretch goal (`docs/future-ideas.md`). Whether it runs
the binary with a machine-readable output mode (`--json`) or links `foldaway_core` through Swift's C++ interop is
chosen after the TUI. Facts found on 2026-12-07 that bear on it:

- Swift cannot catch a C++ exception (unwinding through Swift frames is undefined; trapping was the interop group's
  proposal), and the Looking commands throw `RecordUnreadable`. Linking would need a wrapper that catches and returns
  values.
- Swift's C++ interop documents `std::string`, `std::vector`, `std::optional` and `enum class` (each needing explicit
  conversion) but not `std::variant`, which `begin_run`, `look_backlog` and `look_start` return.
- `start` and `run --backlog` hold the Lock while their question waits. Over `--json`, that needs a long-lived process
  that reads the answer from standard input; `fix`'s two locked Sessions do not.

## Considered options

- **ncurses** (more hand-written drawing per screen) and **notcurses** (a heavier native dependency for the formula):
  rejected for FTXUI.
- **A `foldaway ui` command or a separate binary:** rejected for bare `foldaway`, which the terminal check keeps safe
  for scripts.
- **Editing Rules in TUI forms:** rejected; writing TOML back while keeping comments risks the trust that the rules
  file is the user's own.
- **Watching the database file to refresh:** rejected; file watching stays a stretch goal (ADR 0005).
