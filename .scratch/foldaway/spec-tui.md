# Spec: the TUI

Status: ready-for-agent

Comes from the 2026-12-07 grilling ([ADR 0008](../../docs/adr/0008-tui-first-with-ftxui.md)), the layout prototype's
verdict (2026-12-24) and the questions settled with the user that day. The prototype branch is never merged, so
everything needed from it is written here. Tickets should not need to open it.

Three words mark how firm something is. **Decided**: the user chose it. **Provisional**: how the prototype does it, or
a gap this spec fills; build it this way, and expect the user to change it after living with it. Anything unmarked
follows from a decision or from how the core works.

## Problem Statement

I use foldaway every day, but only through one-shot commands. To see how it is doing I run `status`, then `log`, then
`run --dry-run`, then `unsorted`, and copy Run and Move numbers from one command's output into the next. Repairing a
wrong move means typing a path. Nothing shows me at a glance what moved, what will move next and what needs me.

## Solution

Bare `foldaway` in a terminal opens a full-screen TUI that does everything the CLI does. It looks like a manila folder.
Home shows a Timeline of Runs with the latest Receipt opened up, beside small widgets: when the next Run is, what moved
today, what needs me. Five more tabs show Receipts, what is pending, Unsorted files, Learned rules and the Rules. From
any of them, single keys run now, undo, fix, explain a file, resolve a review or switch a Learned rule.

The TUI is a second adapter over the command groups the core reshape made (Looking, Tidying, Record edits). The CLI
keeps working exactly as it does today.

## User Stories

Opening and leaving

1. As foldaway's user, I want bare `foldaway` in a terminal to open the TUI, so that I need no command to remember.
2. As foldaway's user, I want bare `foldaway` to print help when its input or output is not a terminal, so that scripts and pipes behave as today.
3. As foldaway's user, I want `foldaway --help` and every existing command unchanged, so that nothing I rely on moves.
4. As foldaway's user, I want `q` to close the TUI and give me my terminal back as it was, so that it leaves no mess.
5. As foldaway's user, I want quitting while my Run, undo or fix is working to wait for it to end, so that I never cut it off part way.
6. As foldaway's user, I want a TUI left open never to turn the timer away, so that leaving it open costs nothing.

First-time setup

7. As a new user, I want a welcome screen that makes nothing on disk until I press Enter, so that looking around is free.
8. As a new user, I want to see what a Run would move before I answer anything, so that I know what I am agreeing to.
9. As a new user, I want the Backlog question in a dialog, so that I choose once whether old files are tidied.
10. As a new user, I want leaving the Backlog question to count as No, so that old files are never moved without a Yes.
11. As a new user, I want setup to end by showing `brew services start foldaway`, so that I know how to turn the timer on.
12. As a new user, I want setup to say plainly when it could not finish and why, so that I can put it right.
13. As a new user, I want to be told when the rules file cannot be used during setup, so that I can edit it and try again.

Home

14. As foldaway's user, I want the TUI to open on Home, so that the state of things is the first thing I see.
15. As foldaway's user, I want every Run on a Timeline, newest first, so that I can see what foldaway has been doing.
16. As foldaway's user, I want the latest Run opened up on the Timeline, so that I see which files moved without another key.
17. As foldaway's user, I want to see about how long until the next Run, so that I know when a file will go.
18. As foldaway's user, I want "due now" and "timer off" said plainly, so that a missing countdown never looks like a bug.
19. As foldaway's user, I want to see how many files moved today and on each of the last 14 days, so that I get a feel for its work.
20. As foldaway's user, I want one place that lists what needs me (reviews, a broken rules file, the last error, unread Source folders), so that I miss nothing.
21. As foldaway's user, I want Enter on something that needs me to take me to it, so that I can act on it at once.
22. As foldaway's user, I want to see which files go idle soon, so that I can fix or move one before the timer does.
23. As foldaway's user, I want a count of items waiting in each Source folder, so that I see how full they are.
24. As foldaway's user, I want a mark on the Home tab when something needs me, so that I notice it from any tab.

The other tabs

25. As foldaway's user, I want a list of Receipts with the chosen one in full below it, so that I can read any Run.
26. As foldaway's user, I want each Receipt to show what moved, what was put back, what was left alone and what needs review, so that it says as much as `log --full`.
27. As foldaway's user, I want Pending to show what the next Run would move and what it would leave alone and why, so that I am never surprised.
28. As foldaway's user, I want Unsorted files listed, so that I can fix them or write a Rule.
29. As foldaway's user, I want Learned rules listed with whether each is on, so that I can switch one.
30. As foldaway's user, I want my Rules listed with their conditions, destination and idle time, so that I can see why a file matched.
31. As foldaway's user, I want each problem in the rules file shown with its line, so that I can go and correct it.
32. As foldaway's user, I want files and Receipt groups in the same order as the CLI, so that the two never disagree.
33. As foldaway's user, I want a warning when the Record or a Source folder could not be read, so that an incomplete list never looks complete.

Acting

34. As foldaway's user, I want to run now after one confirm, so that I need not wait for the timer.
35. As foldaway's user, I want a working Run to show what step it is on, so that a few seconds' wait does not look like a hang.
36. As foldaway's user, I want a finished Run's Receipt opened for me with no macOS banner, so that I am told once.
37. As foldaway's user, I want to be told when a Run moved nothing, so that I know it worked.
38. As foldaway's user, I want to undo the chosen Run, so that I can put back any Run without copying its number.
39. As foldaway's user, I want an undo to list what went back and what did not and why, so that I know where every file is.
40. As foldaway's user, I want to fix a file by picking a folder instead of typing one, so that repairing a move is quick.
41. As foldaway's user, I want my Rules' destination folders pinned on top of that browser, so that the usual answer is near.
42. As foldaway's user, I want to add a Learned rule while fixing, only when it could ever fire, so that the next such file goes there by itself.
43. As foldaway's user, I want to be told when the file changed while I was choosing, so that foldaway never moves something I did not see.
44. As foldaway's user, I want `why` on any file in any list, so that I can ask where I am.
45. As foldaway's user, I want to type a file name or path for `why` or `fix`, so that I can ask about a file no list shows.
46. As foldaway's user, I want every match listed when a name I typed fits several files, so that I choose and foldaway never guesses.
47. As foldaway's user, I want to mark a review resolved after looking, so that Runs stop holding that file back.
48. As foldaway's user, I want to switch a Learned rule with one key and no question, so that trying it is quick.
49. As foldaway's user, I want to be asked the Backlog question again when I ask for it, so that I can change my mind as with `run --backlog`.
50. As foldaway's user, I want what Recovery settled shown after my action, so that I hear about a Run that was cut off.

When a Run is already working

51. As foldaway's user, I want run now to say "a Run is already working" and open that Run's Receipt when it ends, so that I get what I wanted.
52. As foldaway's user, I want undo and fix refused while a Run is working, with nothing changed, so that I never act on out-of-date data.
53. As foldaway's user, I want nothing queued for later, so that no file moves at a moment I did not choose.

The rules file

54. As foldaway's user, I want a key that opens `rules.toml` in my `$EDITOR` and checks it when I come back, so that editing Rules is one step.
55. As foldaway's user with no `$EDITOR`, I want it opened in my text editor and checked after each save, so that "checked" is never said too early.
56. As foldaway's user, I want the TUI never to write to an existing rules file, so that the file stays mine.

Staying fresh

57. As foldaway's user, I want a timer Run to show up by itself, so that the screen is never long out of date.
58. As foldaway's user, I want to refresh with a key, so that I can check right now.
59. As foldaway's user, I want to see how old the data is, and a clear warning when refreshing fails, so that I never trust stale data.
60. As foldaway's user, I want to keep moving around while it refreshes or works, so that the TUI never freezes.
61. As foldaway's user, I want my selection to stay on the same file or Run after a refresh, so that I never act on the wrong one.

Look and feel

62. As foldaway's user, I want each colour to mean one thing, so that I can read the screen at a glance.
63. As foldaway's user, I want a word or mark beside every colour, so that I can read it without colour.
64. As a light-theme user, I want a colour set for a light background, remembered between uses, so that the text is readable.
65. As a Terminal.app user, I want it to look right in 256 colours, so that I need no special terminal.
66. As foldaway's user, I want it to work in an 80 by 24 window, so that I can keep it in a corner.
67. As foldaway's user, I want a plain message when the window is too small, so that I never see a broken screen.
68. As foldaway's user, I want to hide the big header, so that I get more room.
69. As a mouse user, I want to click tabs, rows, files and buttons and scroll with the wheel, so that I need not learn keys first.
70. As a keyboard user, I want the keys that work now shown at the bottom and all of them under `?`, so that I can learn as I go.
71. As foldaway's user, I want odd characters in file names shown escaped, so that a file name can never disturb my terminal.

Maintaining it

72. As foldaway's maintainer, I want the TUI to call only the command groups and the Rules, so that the Lock, Recovery and Mover rules hold for it by construction.
73. As foldaway's maintainer, I want the TUI tested by feeding it keys and reading its screen as text, so that tests need no terminal.
74. As foldaway's maintainer, I want the title lettering and the colours each in one place, so that changing them is a small edit.
75. As foldaway's maintainer, I want the exact-text CLI tests unchanged, so that they prove the CLI did not move.

## Implementation Decisions

### Entry and shape

- Bare `foldaway` opens the TUI only when standard input **and** standard output are both terminals. Otherwise it
  prints help as today. The test hook that treats a pipe as a terminal does not open the TUI.
- FTXUI v7.0.3 (commit `f921fad208912747c17d129a8ef75ec7624b6eec`, MIT), pinned in the dependency list like the others.
  The Homebrew formula and its release notes need a matching resource, or the formula refuses to build.
- The TUI is its own library beside the core, linked into the one `foldaway` binary. Only TUI files include FTXUI. The
  TUI never names the Database and never changes a file itself. The boundary tests check all three.
- Inside, three parts:
  - **State:** the current view, selections, open dialog, latest reports and any working action. It takes keys, clicks,
    ticks and results, and returns what to start next (a refresh, a Run, an undo...).
  - **Screens:** pure functions from the state and a window size to an FTXUI element.
  - **Shell:** the FTXUI loop, the background work and the editor. As thin as possible, since tests do not reach it.
- Text a user or the disk controls is escaped once, where it is drawn, as the CLI does.

### Work off the screen's thread

- A dry run and `why` wait 3 seconds for the readiness check, and asking launchd can take a few more. So every look and
  every action runs in the background, and the screen stays usable.
- At most one refresh and one action at a time. A refresh that began before an action ended is thrown away, and a new
  one starts after the action.
- A refresh collects: status, Receipts, Learned rules, the rules check, the dry run and Unsorted files. The quick reads
  show as soon as they are in; the dry run follows. It runs at start, after each action, on `r` and every 30 seconds.
- Each refresh opens fresh unlocked Sessions. If the Record cannot be read, the last good data stays on screen with its
  age. "No Record yet" is an empty state, not an error.
- The dry run, `why` and `fix` get Rules read for their own purpose, as the CLI does. A refresh never creates a rules
  file: with none, the Rules tab says so and the dry run uses the default Rules in memory.
- Selection is kept by identity (the Run, Move or Learned rule number, or the file's path), not by row.
- `q` or Ctrl-C while an action is changing files says foldaway will close when it ends, and then closes.

### The Lock

- **Decided:** each action takes the Lock only for its own length. Nothing is ever queued.
- **Decided:** run now while the Lock is held says "a Run is already working", then opens that Run's Receipt when it
  ends.
- **Decided:** undo, `fix` and the Backlog question are refused with the same kind of message and "nothing was
  changed". When the Run ends the TUI refreshes, and the user presses the key again on fresh data.
- To know when that Run ends, the TUI needs one new small question to the core: is the Lock held right now? Answering
  it never creates the lock file. The TUI asks only after a refusal, about once a second, until the Lock is free. It
  never asks while idle, so an open TUI cannot get in the timer's way.
- The holder may be another foldaway command, or a Run that moves nothing. If no new Receipt appears, the TUI says
  that it ended without moving anything.
- Two dialogs hold the Lock while they wait, as in the CLI: setup's Backlog question and `run --backlog`'s. The dialog
  says that the timer waits meanwhile.

### Actions

- **Run now** calls the manual Run. **Decided:** a spinner with two steps, "Checking that files have finished
  downloading" and "Moving files". The TUI passes in a Clock that reports when the readiness wait starts and ends, so
  the core does not change. There is no live count. No banner is shown.
- **Undo** acts on the chosen Run, and is offered only when its Receipt says it can be undone. The confirm dialog says
  that a file that changed, or whose old place is taken, is left where it is. (The prototype's text said it would get
  "(2)", which is wrong.)
- **Fix** follows the core's three calls: look, check the folder, do it. The Lock is not held while the user browses.
  1. The look runs when `f` is pressed. Any ending that may not ask is shown as a message.
  2. **Decided:** a folder browser opens in the file's current folder, with the Rules' destination folders that exist
     pinned on top. It picks existing folders only and never makes one. Hidden folders are left out. A folder that
     cannot be read says so.
  3. The confirm step shows from, to and, only when the core offers it, "from now on, move .ext files here", off until
     `l` turns it on. When the core does not offer it, the reason is shown.
- **Why** shows the file's stories and what a Run would do with it now, with a spinner during the readiness wait. `f`
  goes on to fix.
- **Type a file** (`/`): one line, taking what the CLI takes (a path or a bare name). Enter shows `why`; `f` there goes
  on to fix with the text as typed. If fix finds several matches, they are listed to choose from, and the chosen full
  path is looked up again. No match, or a Source folder that could not be read, is said as in the CLI.
- **Resolve** marks the chosen Move resolved. Its dialog names both places to look first.
- **Learned rule on/off** acts at once, and names any other rule for that extension that was switched off.
- **Backlog again** (`b`): offered only while a Backlog cutoff is saved. Yes tidies the Backlog in this Run; No keeps
  it and runs; Esc changes nothing and lets the Lock go. Home shows a quiet line with the cutoff's date while there is
  one.
- Every ending a report can have gets its own message. What Recovery settled is shown before the action's result.

### First open

- Shown when foldaway has no Record yet, even if a rules file is already there. With a Record but no rules file, Home
  opens as usual and lists the missing file under Needs you.
- **Decided:** a welcome screen comes first, saying what setup will make. Nothing is made until Enter; `q` leaves with
  nothing on disk. Enter starts setup's look, which takes the Lock and makes the rules file if there is none and the
  database.
- Then the dry-run summary by Rule, the count left alone by reason, and the Backlog question.
- **Decided:** Esc or `q` at the question saves No, the same as an empty answer in the CLI.
- The last screen says what was chosen and shows `brew services start foldaway`. foldaway never edits launchd.
- If the rules file cannot be used, setup shows the problems, and `e` opens the file before trying again.

### Layout

**Decided:** Home first; the whole app is a manila folder; a big first tab with the name, which is also Home; five
small slanted tabs; the Timeline as Home's body with rounded widgets beside it; the pie clock; a clickable button that
hides the header; no gradients; little space between the tabs and the content.

From the prototype at 140 columns (fake data; "by timer" and "by you" are dropped, see below):

```
╭──────────────────────────────────────────────────╮                                           ● timer on, idle   17:30:11    ▴ hide header
│  ╔════ ╔═══╗ ║     ╦═══╗ ╔═══╗ ║   ║ ╔═══╗ ║   ║  ╲
│  ║     ║   ║ ║     ║   ║ ║   ║ ║   ║ ║   ║ ║   ║   ╲
│  ╠═══  ║   ║ ║     ║   ║ ╠═══╣ ║ ║ ║ ╠═══╣ ╚═╦═╝    ╲
│  ║     ║   ║ ║     ║   ║ ║   ║ ║ ║ ║ ║   ║   ║       ╲
│  ║     ╚═══╝ ╚════ ╩═══╝ ║   ║ ╚═╩═╝ ║   ║   ║        ╲    ____________   ___________   ____________   _________________   _________
│  1 Home !                                 v0.1.1       ╲  ╱ 2 Receipts ╲ ╱ 3 Pending ╲ ╱ 4 Unsorted ╲ ╱ 5 Learned rules ╲ ╱ 6 Rules ╲
│                                                         ╰────────────────────────────────────────────────────────────────────────────────╮
│   Timeline   newest first · → steps into the latest Run                         ╭───────────────────────────╮ ╭────────────────────────╮ │
│                                                                                 │ ◷ NEXT RUN                │ │ ↗ TODAY                │ │
│   ◉  Run 42   today 14:30   moved 5                                             │   ⣠⠴⠒⣶⣶⣤⡀                 │ │ █▀▀                    │ │
│   │                                                                             │ ⢀⡞⠁  ⣿⣿⣿⣿⣆  about 12 min  │ │ ▀▀█                    │ │
│   │      Rule "Invoices", 2 to ~/Documents/Invoices:                            │ ⢸    ⢿⣿⣿⣿⣿  left          │ │ ▀▀▀                    │ │
│   │        invoice-2026-11.pdf                                                  │ ⠘⣆   ⠈⢿⣿⣿⡟                │ │ files moved            │ │
│   │        Stripe-receipt-1043.pdf                                              │  ⠈⠳⢤⣀⣀⣨⠿⠋                 │ │ 46 in 14 days          │ │
│   │      Rule "Installers", 1 to ~/Archive/Installers:                          │ every 30 min              │ │                        │ │
│   │        Docker.dmg                                                           ╰───────────────────────────╯ ╰────────────────────────╯ │
│   │      Left alone:                                                            ╭──────────────────────────────────────────────────────╮ │
│   │        not idle yet: 2                                                      │ ! NEEDS YOU                                          │ │
│   │        still downloading: 1                                                 │  Needs review: taxes-2025.zip                    !   │ │
│   │                                                                             │  5 Unsorted files: no Rule matches them      Enter   │ │
│   │                                                                             │  3 files move on the next Run                Enter   │ │
│   ●  Run 41   yesterday 16:00   moved 3                                         │  rules.toml: 1 problem                       Enter   │ │
│   │  Images 3                                                                   ╰──────────────────────────────────────────────────────╯ │
│   │                                                                             ╭──────────────────────────────────────────────────────╮ │
│   │                                                                             │ ▮ MOVED PER DAY                                      │ │
│   ●  Run 40   Dec 6 10:12   undid Run 39                                        │             ██          ▂▂          ▅▅               │ │
│   │  back to ~/Downloads 1                                                      │ ██    ██ ▆▆ ██ ▃▃    ██ ██ ██    ▆▆ ██ ██            │ │
╰─ refreshed 1 s ago ───────────────────────────────────────────────────────────────────────────────────────────────────────────────────╯
 n run now  u undo Run  f fix  w why  x resolve  e edit rules  r refresh  Tab view  ←→ pane  ? keys  q quit
```

- **Title.** Provisional ("for now"; look again after about a week with the real TUI). The fallback is the same letters
  in plain heavy lines. The Double line letters are the five rows above, one space apart. The fold sits between
  the third and fourth rows: cream `#F3EAD4` above, manila `#CC994C` below. While a Run works, the fold travels down
  the letters. On other tabs the title dims to 60%. Lettering, fold and colours live in one place.
- **Timeline.** `◉` marks the latest Run, `●` the others, on a dark grey line. The latest is opened up as a full
  Receipt; the others get one line (each Rule and its count). Two blank rows separate Runs. The text never overwrites
  itself: when a line is too long the end is cut, starting with the least important part. Inside a Receipt, lines wrap onto the next row instead (ticket 42).
- **Widgets** (provisional), 56 columns wide, top to bottom: Next Run and Today side by side; Needs you; Moved per day;
  Going idle soon; one per Source folder in rules-file order. Those that do not fit are reached by scrolling.
  - *Needs you:* reviews not resolved, rules file problems, the last error, Source folders not read, then the Unsorted
    count and how many files the next Run moves. Only the first four put `!` on the Home tab.
  - *Today* and *Moved per day* count files moved by Runs and fixes, not undos, on the local date each Run started.
  - *Source folder:* how many items its dry run lists, in large digits.
- **Other tabs** (provisional): a list above its detail, two panes, the list about 30% of the height. The focused pane
  has a heavy manila border.
- **Dialogs:** a box centred over the view with its keys on the last line.
- **Bottom edge:** the data's age on the left, or the warning; short messages on the right for about 8 seconds. Below
  it, the keys that work on the current selection.

### Window sizes

**Decided**, with these steps:

| Columns | Title tab | Tab names | Home |
|---|---|---|---|
| about 138 and up | Double line | full | Timeline and widgets |
| 117 to 137 | Double line | short (Rcpt, Pend, Uns, Lrnd, Rules) | Timeline and widgets |
| 116 | smaller plain block letters | short | Timeline and widgets |
| 100 to 115 | smaller plain block letters | short | Needs you above the Timeline |
| 80 to 99 | one-line "foldaway" tab | short | Needs you above the Timeline |
| under 80, or under 24 rows | "make the window larger", and `q` still quits | | |

- Provisional: under 30 rows the one-line tab is used at any width, since the big title takes eight rows.
- With the header hidden, the one-line tab is used and the timer's state and time left move to the top right.

### Colours

**Decided:** the Stationery palette, one meaning per colour. Everything else is the terminal's own text colour.

| Meaning | Colour | Used for |
|---|---|---|
| foldaway itself | `#F0B45A` manila | folder outline, open tab, selected row (ink `#261E16` on it), focused pane, keys |
| moved | `#8FB880` green | Timeline dots, Today, moves per day |
| coming up, or a Run working | `#7CA2CC` blue | the pie, going idle soon, "→ Invoices" in Pending |
| needs you | `#E86C5E` red | needs review, a rules file problem, `!` on Home, the stale-data warning |
| put back | `#B898D4` purple | undo Runs, and Runs undone in full |
| left alone, small detail | `#9A958C` grey | not idle yet, no matching Rule, times, hints |
| borders | `#4E4A44` dark grey | unfocused panes and widgets |

- **Decided:** a second set for light backgrounds with the same meanings in darker inks (each text colour at least
  4.5:1 contrast on white, title included). `c` switches sets, and the choice is remembered. There is no automatic
  detection.
- FTXUI maps colours to the nearest of 256 or 16 by itself and honours `NO_COLOR`. Colour never carries meaning alone:
  a word, mark or position always says it too, and the selected row stays visible with no colour.

### Keys

**Decided:**

| Key | Does |
|---|---|
| arrows or `hjkl` | move in a list, or between panes |
| Enter / Esc | open or pick / go back |
| Tab, Shift-Tab, `1` to `6` | switch view |
| `n` | run now |
| `u` | undo the chosen Run |
| `f` `w` | fix, why (the chosen file) |
| `/` | type a file name or path |
| `x` | resolve a review |
| `t` | Learned rule on or off |
| `b` | ask the Backlog question again |
| `e` | edit `rules.toml` |
| `r` | refresh |
| `c` | dark or light colours |
| `H` | hide or show the header |
| `?` `q` | keys and what the colours mean, quit |

- **Decided:** run now, undo, fix and resolve ask first. Enter or `y` confirms; Esc or `n` cancels. A Learned rule
  switch and opening `rules.toml` act at once.
- A key with nothing to act on says what to choose first.
- Clicking a tab, row, file or button, and the wheel, work as in the prototype. While a dialog is open, clicks behind
  it do nothing.

### Editing the rules file

- **Decided:** with `$EDITOR` set, the TUI hands the terminal over (FTXUI's `App::WithRestoredIO`) and checks the Rules
  on return.
- **Decided:** with none, it opens the file with `open -t`, stays up, and says the file is open in the text editor. It
  looks at the file every couple of seconds and checks again after each save, until the TUI closes. Many editors save
  by replacing the file, so it compares the file at that path each time, not one opened file.
- The path is passed as an argument, never pasted into a shell command. An `$EDITOR` holding arguments (such as
  `code -w`) works.
- With no rules file, `e` offers to make the default one, as `rules check` does.

### What the core gains

Kept small. No existing command's text or exit status changes.

- **When the timer last started a Run** (decided). A timer Run that moves nothing saves nothing today, so the last
  saved Run cannot tell. The timer's Run saves its start time once its locked Session has opened the Record;
  `status`'s report gains it. Failing to save it never stops or fails a Run. A timer Run before setup still makes
  nothing.
  - The pie counts 30 minutes from it: "about 12 min left"; "due now" once overdue (the Mac slept, or that Run was
    turned away); "every 30 min" when no start is saved yet; "timer off" when launchd says so.
- **The colour set chosen**, saved without the Lock, as the other Record edits are. Before there is a Record it is not
  saved.
- Both need one new database upgrade step, added at the end, and the Record's glossary entry updated in the same
  change.
- **When a waiting file becomes idle**, as a time beside today's words in the Plan's decisions, so Going idle soon can
  sort. The words stay the same.
- **Whether the Lock is held now** (see The Lock).
- **A folder's subfolders**, for the browser, read through the Filesystem's existing listing.
- Moves per day needs nothing new: each Receipt already has its start time and count. (The verdict expected a new
  read.)

### Prototype details the core does not have

Leave these out rather than add them: who started a Run ("by timer", "by you"); how many files a Learned rule has
matched. Some shapes also differ: a Learned rule is an extension and a folder, not a name pattern with a Source
folder; Source folders belong to the whole rules file, not to one Rule; and a rules file with any problem cannot be
used at all, so there is no "usable, 1 problem".

## Testing Decisions

- A good test does what a user does and checks what they would see. It never checks private state or element structure.
- **One new seam, agreed with the user: keys in, screen text out.** A test gives the TUI reports (made by hand, or by
  the real command groups on a temp home), feeds it keys, clicks, ticks and results, then renders it at a fixed size
  and reads the text. It also checks which work the TUI asked to start. Time comes from a fixed Clock.
- Covered there: every view with data, empty and with a read failure; every key and dialog; every report ending that
  has its own message; Lock held for each action; stale data; selection kept across a refresh; setup, including
  leaving the question; and sizes 80, 100, 116, 117 and 140 columns, plus too small. Colours are checked only where
  they carry meaning, by reading a cell's colour.
- The core additions are tested at the existing seam, calling the command groups in-process on a temp home with a real
  SQLite Record. The timer start needs cases for a Run that moves nothing, one before setup, and one turned away by the
  Lock.
- Bare `foldaway` through a pipe still prints help: the existing test stays as it is. All exact-text CLI tests stay
  unchanged.
- The boundary tests gain the FTXUI and TUI rules.
- The shell (loop, threads, editor hand-over) has no automated test, and the binary is not driven in a pseudo-terminal
  (ADR 0008). Each ticket that touches it lists what was checked by hand. The colours are checked by eye in
  Terminal.app (256 colours) and on a light theme.
- Prior art: the in-process Looking and Tidying tests with their Session fixture; the Planner tests with a fixed Clock;
  the boundary tests.

## Out of Scope

- The GUI, a `--json` output, and any new CLI command or change to CLI text.
- Editing Rules in forms, or writing to an existing rules file.
- Making, renaming or deleting folders from the TUI.
- Live "moving 2 of 3" counts, and knowing exactly when launchd will fire next.
- Queueing an action, watching the database or Source folders, and detecting a light background.
- Starting or stopping the timer. foldaway never edits launchd.
- Themes beyond the dark and light sets, and changing keys.
- Searching inside lists, and the stretch ideas in `docs/future-ideas.md`.

## Further Notes

- **Keep development builds away from the real Record.** The new database step makes a Record that the installed 0.1.1
  refuses to open, as it is newer than 0.1.1 knows, so the timer would stop working. Until a release with the TUI is
  installed, try builds in a throwaway home folder.
- After about a week of real use, look again at the title lettering and everything marked provisional.
- The keys and the state are where most of the behaviour is. A first ticket that opens the folder frame on real status
  and Receipts, with `q`, `r` and the 30-second refresh, would prove the whole path early.
