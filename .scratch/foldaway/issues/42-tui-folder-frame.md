# 42: Bare `foldaway` opens the TUI on real Receipts

**What to build:** Typing `foldaway` in a terminal opens a full-screen TUI inside a plain folder outline with two tabs. Home shows the facts `status` gives, as simple lines; Receipts lists every Run, newest first, with the chosen Receipt in full below. Move with the arrows or `hjkl`, switch with Tab, Shift-Tab or the numbers, refresh with `r`, quit with `q`. It also refreshes by itself every 30 seconds, so a timer Run shows up. This ticket sets the pattern (State, Screens, Shell, and tests that feed keys and read screen text) that every later ticket follows.

**Blocked by:** None (can start immediately)

**Status:** done

Spec: `.scratch/foldaway/spec-tui.md`, sections: Entry and shape; Work off the screen's thread; Colours (dark set only); Testing Decisions. Read GLOSSARY.md and ADRs 0007 and 0008 first. Try it by hand only in a throwaway home folder, never the real one (spec, Further Notes).

- [x] Bare `foldaway` opens the TUI only when standard input and standard output are both terminals; otherwise it prints help, and the existing no-arguments test is unchanged. The test hook that treats a pipe as a terminal does not open the TUI
- [x] FTXUI is pinned at the spec's commit, with the matching Homebrew resource, build flag and release notes; the workflow check that resources match the pins covers it
- [x] The TUI is its own library beside the core. The boundary tests check that only TUI files include FTXUI, and that the TUI never names the Database or changes a file itself
- [x] Every look runs in the background, at most one refresh at a time, and the screen stays usable meanwhile
- [x] A refresh collects status and Receipts at start, on `r` and every 30 seconds; the age of the data is shown. When the Record cannot be read, the last good data stays with a clear warning
- [x] Selection stays on the same Run after a refresh that adds a newer one
- [x] A Receipt says as much as `log --full`: moved, put back, left alone and needs review, with groups and files in the CLI's order
- [x] With no Record yet the TUI says foldaway is not set up and to run `foldaway start` (ticket 54 replaces this), and makes nothing on disk
- [x] Names from the disk or the user are escaped once, where they are drawn
- [x] The Stationery dark colours live in one place, by meaning; a word or mark says the same thing as each colour
- [x] Tabs that later tickets build are left out, not shown empty. The keys that work now are on the bottom line
- [x] The test pattern is written down briefly where the TUI's tests start
- [x] Every existing CLI test passes unchanged

## Outcome (2026-12-24)

Bare `foldaway` opens the TUI. 655/655 tests pass with sanitizers.

- **Parts.** `src/tui_state` (State), `src/tui_screens` (Screens), `src/tui_refresh` (the looks one refresh runs) and
  `src/tui` (Shell), in the library `foldaway_tui`. The files stay flat in `src/`, so the boundary tests that were
  already there cover them. `main` chooses between the TUI and the CLI; the core never depends on the TUI.
- **One thread touches the State.** The refresh runs in the background and only returns its result; the loop collects
  it. On quitting, the terminal is given back first, then a refresh still at work is waited for (launchctl can take 3
  seconds at most).
- **A Receipt's lines are shared.** `receipt_lines` (`receipt_text.hpp`) gives them with what each is about, `log`
  prints them and the TUI colours them, so the two cannot differ. Home prints `status`'s own lines for now (ticket 45
  replaces them).
- **`StatusReport::has_record`** is new: "no Record yet" and "a Record with no Runs" looked the same.
- **Lines too long are folded** onto the next row instead of cut, so a narrow window never hides where a file went.
  Ticket 44 says to cut lines at the end; it should keep folding in the Receipt.
- **A refresh counts from when it began**, both for its age and the 30 seconds. `r` while one is at work does nothing.
- **The first Run shown stays chosen** when a newer one arrives, even if no key was pressed.
- The focused pane already has the heavy manila border ticket 44 asks for; something had to show which pane is active.
- FTXUI is built with AddressSanitizer when we are, because lists pass between it and our code.
- Mouse tracking is off until ticket 56, so the terminal's own text selection works.

`/code-review` (two reviewers) then led to these changes: the chosen line in a Receipt or on Home stays on the same
words when a refresh adds lines above it, not on the same row; the palette gained its blue, used for a Run still working
(`○`, "not finished"). Home's needs-review lines stay in the plain colour until ticket 45 replaces them.

Checked by hand (tmux, throwaway home folders, a stand-in for launchctl):

- No Record: says to run `foldaway start`, and the home folder stays empty.
- A Run made from another process shows up within 30 seconds, with the older Run still chosen.
- With the database replaced by rubbish, `r` keeps the old data with the red warning; put back, `r` clears it.
- Making the window 80 by 24 while open. `q` and Ctrl-C exit with status 0 and give the terminal back.
- With the hook that takes a pipe as a terminal set, a piped input still prints help on a real terminal output.
- `foldaway | cat` and `foldaway < /dev/null` print help.
- A Release build with no network, given the sources as the formula does. The Homebrew workflow itself has not run.
