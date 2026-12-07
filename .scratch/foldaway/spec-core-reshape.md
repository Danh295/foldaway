# Spec: reshape the core before the TUI and GUI

Status: ready-for-agent

Comes from the 2026-12-06 architecture pass (`/improve-codebase-architecture`, then `/grill-with-docs`) on branch
`arch-pass`. Background: [ADR 0007](../../docs/adr/0007-tui-and-gui-before-outside-users.md). The **Record** glossary
term was added in the same pass.

## Problem Statement

I want to build a full TUI and a working GUI on top of foldaway before anyone else uses it. Today every command is one
function that opens foldaway's Record, takes the Lock, runs Recovery, configures the Planner, does the work, writes
sentences to the terminal and reads answers from it, all in one body. A TUI or GUI can reuse none of that without
copying the sentences or the terminal questions.

The core modules make it worse. Their interfaces are wider than what they do, and the rules for using them live in
callers and comments. Opening the Record follows an order (data folder, Lock, database, Recovery) that eight command
functions spell out by hand, and an unreadable Record is handled four different ways. Getting the Rules a Run uses is a
six-step recipe, mostly in the CLI, in an order nothing enforces. The Planner has one verb but about fifteen public
members, and each caller configures it by hand. The Mover repeats part of the Planner's checks through fields it should
not see. The Record hands out raw, string-typed rows, so `log`, `why`, `status`, `review`, `undo` and `fix` each work
out "what happened" for themselves. Skip reasons are stored as their display wording, which `status` matches as text.
Small helpers are duplicated across files.

I want the core simple to operate and easy to keep in my head: fewer, deeper modules with small interfaces, so that
the TUI, the GUI and the CLI all sit on the same seam, and so that I (and Claude) can change one concept in one place.

## Solution

Reshape the core into a few deep modules without changing anything foldaway does. Every command prints exactly the
same text and returns the same exit status as today, and every existing test passes unchanged.

- A **Session** is the only way to reach foldaway's Record. An unlocked Session looks without taking the Lock and never
  creates anything. A locked Session makes the data folder, takes the Lock, runs Recovery first and hands back what
  Recovery found.
- A **Rules** module gives each purpose (a Run, a preview, a check or setup, a fix) the finished Rules, with problems
  as values.
- The **Planner** gives a Plan for a named purpose, and owns the check of whether a Move is still valid just before
  it happens.
- A **Record** module answers questions about what foldaway has saved in glossary words, with typed values, and makes
  the small saves that never touch a file.
- The **Mover** can only be used inside a locked Session and checks its own preconditions.
- The commands are grouped into three modules (**Looking**, **Tidying**, **Record edits**) that take plain inputs and
  return reports. They never print and never read the terminal. The CLI becomes one adapter that renders reports as
  today's text and exit status. The TUI and GUI will be the second adapter.
- The questions (`start`, `run --backlog`, `fix`) become two calls: one that looks and returns what the question
  needs, and one that takes the answer.

## User Stories

1. As foldaway's user, I want every command to print exactly what it prints today, so that the reshape changes nothing I rely on.
2. As foldaway's user, I want every command to return the same exit status as today, so that scripts and the timer behave the same.
3. As foldaway's user, I want the 30-minute timer to keep working exactly as before, so that my Downloads keep getting tidied during the reshape.
4. As foldaway's user, I want a TUI that is merely open never to turn the timer away, so that leaving it open costs nothing.
5. As a TUI or GUI author, I want to read the status, the Receipts and the Moves needing review without taking the Lock, so that browsing never blocks a Run.
6. As a TUI or GUI author, I want to take the Lock only for the length of one action, so that the timer and I share it fairly.
7. As a TUI or GUI author, I want every command's result as a value I can lay out myself, so that I don't parse the CLI's sentences.
8. As a TUI or GUI author, I want the Recovery outcome of a changing action as a value, so that I can show what was settled in my own way.
9. As a TUI or GUI author, I want to ask `fix`'s questions in my own dialog, so that a terminal is not needed to repair a move.
10. As a TUI or GUI author, I want to ask the Backlog question in my own dialog while the Lock is held, so that a timer Run cannot move the Backlog while I wait for an answer.
11. As a TUI or GUI author, I want "the file changed while you answered" as a distinct outcome of `fix`, so that I can tell the user to try again.
12. As a TUI or GUI author, I want "there is no Run N", "Run N is an undo" and "nothing left to put back" as distinct undo outcomes, so that I can word them myself.
13. As a TUI or GUI author, I want a failure before any file was touched to come back as an error I must handle, so that I can say "nothing was moved".
14. As a TUI or GUI author, I want a failure after some files moved to come back as part of the report, next to what did move, so that I can say which files moved.
15. As a TUI or GUI author, I want "no Record yet" told apart from "the Record cannot be read", so that a fresh install doesn't look like a broken one.
16. As a TUI or GUI author, I want the Plan a Run would make now, with the same holds, Backlog and Learned rules a Run uses, so that my "what would move" view matches what the timer does.
17. As a TUI or GUI author, I want a file's story (the Run, Rule and time of each Move, its fix chain, whether it was put back) as a value, so that I can show `why` my own way.
18. As a TUI or GUI author, I want each Receipt's facts (moved, put back, left alone by reason, needing review, whether it is undoable) as a value, so that my Receipt view and the CLI's agree.
19. As a TUI or GUI author, I want to decide for myself whether to show the macOS banner after a Run, so that a GUI doesn't show two notifications.
20. As a TUI or GUI author, I want exit status to be the CLI's concern only, so that my surface never deals with exit codes.
21. As foldaway's maintainer, I want one place that knows how to open the Record (data folder, Lock, database, Recovery first), so that no command can forget Recovery.
22. As foldaway's maintainer, I want a command that changes files to be unable to start without Recovery having run, so that ADR 0001's rule holds by construction.
23. As foldaway's maintainer, I want the Mover usable only inside a locked Session, so that "the caller holds the Lock" is no longer a comment.
24. As foldaway's maintainer, I want one place that decides what to do when there is no rules file, so that the refuse, default-in-memory and create-default rules don't live in the CLI.
25. As foldaway's maintainer, I want foldaway's own data folder always left out of the Source folders by the Rules module, so that no new command can forget it and move the lock file.
26. As foldaway's maintainer, I want enabled Learned rules added after my own Rules in one place, so that "Learned rules lose every tie" is true by construction.
27. As foldaway's maintainer, I want `rules check` to report a destination inside foldaway's data folder through the Rules module, so that both forms of the data-folder rule live together.
28. As foldaway's maintainer, I want rules problems returned as values in file order, so that the CLI only formats them.
29. As foldaway's maintainer, I want the Planner asked for a Plan by purpose (for a Run, preview, setup summary, match only), so that today's deliberate differences are named, not hand-configured.
30. As foldaway's maintainer, I want the needs-review holds, the Backlog cutoff and the reserved folder handed to the Planner from the Session, so that callers never set them one by one.
31. As foldaway's maintainer, I want the Planner to own "is this Move still valid?" just before a rename, so that every "may this file move" rule is in one module.
32. As foldaway's maintainer, I want the Decision fields that only the re-check reads to be private to the Planner, so that the Mover can't depend on them.
33. As foldaway's maintainer, I want the Mover to stop calling the idle check directly, so that idle logic has one caller.
34. As foldaway's maintainer, I want `fix`'s check of the chosen folder to go through the Planner's own verb, so that `fix` doesn't rebuild the Source folders by hand.
35. As foldaway's maintainer, I want one Record module for everything foldaway has saved, so that "what happened" is worked out once.
36. As foldaway's maintainer, I want Move states and Run kinds typed when they leave the Record, so that no command compares strings like "needs_review" or "undo".
37. As foldaway's maintainer, I want every match and parse of stored Skip reason text inside the Record, so that a wording change can only break one module.
38. As foldaway's maintainer, I want fix-chain reconstruction to live in the Record, so that `why` only renders it.
39. As foldaway's maintainer, I want "what counts as moved" (done or undone) defined once, so that the Receipt, `why` and `status` can't disagree.
40. As foldaway's maintainer, I want "which Run does undo take" answered by the Mover through the Record, so that the undo command is a thin call.
41. As foldaway's maintainer, I want "is this a file foldaway moved" answered in one place, so that `fix`'s identity check isn't spread over the command.
42. As foldaway's maintainer, I want the small saves that never touch a file (resolve a review, keep or clear the Backlog cutoff, add or switch a Learned rule, save or clear the last error) next to the reads of the same facts, so that each save and its precondition live together.
43. As foldaway's maintainer, I want those small saves to keep today's Lock rules, so that `review resolve` and `rules learned on/off` still never wait on a Run or run Recovery.
44. As foldaway's maintainer, I want no command to touch the Database directly, so that the database is private to Session, Record and Mover.
45. As foldaway's maintainer, I want the Mover to report a failure one way (an error before any file is touched, a report field after), so that callers check one channel.
46. As foldaway's maintainer, I want the Mover's `recover` and `undo` not to need a Planner they never use, so that the Mover's interface asks only for what it uses.
47. As foldaway's maintainer, I want the commands grouped by what they may change (Looking with an unlocked Session, Tidying with a locked Session, Record edits with an unlocked Session that never takes the Lock), so that the Lock question is answered by which module a command is in.
48. As foldaway's maintainer, I want commands to take no output streams and no standard input, so that their behaviour is testable without a terminal.
49. As foldaway's maintainer, I want exit-status rules in one place in the CLI adapter, so that "manual Run exits 1 when Recovery flagged a Move" and the timer's rules aren't scattered.
50. As foldaway's maintainer, I want the CLI adapter to show the banner after the Lock is let go, so that waiting on the banner never turns another Run away.
51. As foldaway's maintainer, I want `start` and `run --backlog` to ask while their locked Session stays open, so that the timer can't tidy the Backlog mid-question.
52. As foldaway's maintainer, I want `fix` to look in one locked Session, let the Lock go while asking, and do the move in a second locked Session that re-checks nothing changed, so that today's two-look protocol becomes the interface.
53. As foldaway's maintainer, I want every test hook read in one module at start-up and handed to the module that needs it, so that no other module calls getenv or carries a hooks `#ifdef`.
54. As foldaway's maintainer, I want an optimised build still to contain no test hooks, so that the shipped binary can't be steered.
55. As foldaway's maintainer, I want one pluralising helper and one lowercasing helper, so that copies can't drift.
56. As foldaway's maintainer, I want name folding to live with the text helpers rather than in the Planner's header, so that `why` and `fix` don't depend on the Planner for it.
57. As foldaway's maintainer, I want the unused Move-state type either used by the Record or removed, so that no dead vocabulary remains.
58. As foldaway's maintainer, I want small modules that only group "things used near the start of a command" to be absorbed into the module whose concept they serve, so that each concept lives in one place.
59. As foldaway's maintainer, I want each reshape step to add the new module beside the old code, move callers over, and then delete the old code with every test green, so that the branch is always shippable.
60. As foldaway's maintainer, I want new in-process tests at the command groups' interface, so that most behaviour is tested without starting a process per case.
61. As foldaway's maintainer, I want targeted tests at Session, Rules, Planner and Record for behaviour a command can't easily reach, so that their own rules are pinned.
62. As foldaway's maintainer, I want the existing exact-text binary tests kept unchanged, so that they prove the reshape changed nothing.
63. As Claude implementing a ticket, I want each module's interface to say what it does in glossary words, so that I can change it without reading every caller.
64. As Claude implementing a ticket, I want a ticket's new module to be testable through its interface alone, so that I can drive it test-first.
65. As foldaway's user, I want the timer's before-setup behaviour (no rules file and no data folder: make nothing, exit 0) unchanged, so that installing before `start` stays harmless.
66. As foldaway's user, I want a timer Run that can't use the rules file still to save that as the last error, so that `status` can tell me why nothing happened.
67. As foldaway's user, I want `status`'s timer, rules-file and last-error lines unchanged, so that I read it the same way.
68. As foldaway's user, I want the dry run and `why` still to work when the Record can't be read, with the same warning, so that looking never fails harder than today.

## Implementation Decisions

### Ground rules

- No behaviour changes. Every command's output text, its order within stdout and within stderr, and its exit status
  stay as they are. A real bug found along the way becomes its own ticket.
- The order *between* stdout and stderr may shift, because reports are rendered after the work instead of printed as
  it goes (user decision, 2026-12-06). This is visible only where both streams land in one file: the Homebrew
  service's log, which the README offers as a plain history of what the timer did. A timer Run's Receipt lines and its
  problem lines keep their own order but may come out in a different order relative to each other there.
  Output cut short by a crash is not a concern: stdout to a pipe or file is already buffered and lost on a kill today.
- The failure rule for every new module: a failure before any file is touched comes back as an error the caller must
  handle; a failure after some files moved is a field in the report, next to what did move. This replaces bool-plus-print
  helpers, "a null database means empty", and the Mover's double channel (a thrown error plus an error string).
  Exception for the Tidying commands (user decision, 2026-12-06, ticket 33): their endings before any file is touched
  (Lock held, rules unusable, Session failed, intent record not saved, ...) come back as a report kind the caller must
  switch on, not as a thrown error, because notices and Recovery's outcome gathered before the failure must still be
  shown.
- Each step adds the new module beside the old code, moves callers over, then deletes the old code. Every existing test
  passes at each step.

### Session

- The only way to reach foldaway's Record. It is short-lived: one per command, and later one per TUI or GUI action.
  The two kinds are named by the Lock.
- **Unlocked Session:** takes no Lock and never creates the data folder or the database. It tells "no Record yet" apart
  from "the Record cannot be read". It may make the Record's small saves that today happen without the Lock (resolve a
  review, switch a Learned rule). The existing step that brings an older database's schema up to date on opening still
  happens, as today. Used by Looking and Record edits.
- **Locked Session:** takes the Lock (quietly giving up when the caller says so, for the timer), opens the database and
  runs Recovery before anything else. It returns Recovery's outcome as a value, including whether Recovery flagged a
  Move as needing review. A Recovery that can't be saved is a before-anything error. The Lock is held for as long as the
  locked Session exists and let go when it ends. Used by Tidying.
- A locked Session either **creates** (makes the data folder and the database: `run`, `start`, `fix`'s second look) or
  **opens only if a Record exists** (`undo`, `fix`'s first look): with no database it makes nothing at all, not even the
  data folder, takes no Lock and says so, so the command can answer "nothing to undo" as today.
- The Session supplies the Filesystem: the real one for an unlocked Session, and for a locked Session the one test
  builds can steer (as the file-changing commands get today). Clock and the home folder are inputs, so tests pass their
  own.
- Absorbs today's command-setup helpers (taking the Lock, opening the database, recovering first, holding files
  needing review), which are then deleted.

### Rules

- One call per purpose returns the finished Rules plus problems and notices as values. The purposes:
  - **Run / fix:** no rules file means refuse (files are moved only by Rules the user has a file for).
  - **Preview** (dry run, `why`, `unsorted`): no rules file means the default Rules in memory, with a notice; nothing is
    written.
  - **Check / setup** (`rules check`, `start`): create the default rules file when there is none (never replacing one).
    Check also reports a destination at or below foldaway's data folder as a problem.
- Every purpose leaves out a Source folder that is foldaway's own data folder (by any spelling or link), with today's
  warning as a notice.
- Enabled Learned rules are added after the user's own Rules for the Run, preview and setup purposes, read through the
  Session. Check and fix do not add them, as today (`rules check` counts only the rules file).
- Problems come back in file order. The CLI formats them as today's lines.
- A timer Run's rules problems also come back as plain lines for saving as the last error.
- The rule matcher stays a small pure module underneath, unchanged.
- The rule representation keeps a tag saying whether a Rule came from the rules file or is a Learned rule (and which).
- The Config parser keeps its job (parse text into a rules file plus problems). The missing-file policy, the data-folder
  rules and the Learned-rule step move from the CLI into the Rules module.

### Planner

- Asked for a Plan with a purpose:
  - **For a Run:** everything, with the readiness wait.
  - **Preview:** the same as a Run. Used by the dry run and `why`. When the Record can't be read, the Plan is made
    without holds and Learned rules, and a warning comes back as a value naming the command, as today.
  - **Setup summary:** used by `start`. The Backlog is shown, not held back.
  - **Match only:** used by `unsorted`. Only which Rule matches; no dates, destinations or readiness wait.
- The needs-review holds, the Backlog cutoff and the reserved data folder come from the Session, not from caller-by-caller
  setters.
- The Planner owns the re-check of one Decision just before its rename: still settled, still idle at the time of the
  check (as today, not the Plan's time), folders unchanged, destination still usable. The Mover asks for this re-check
  and no longer reads the Decision fields it reads today, which become private to the Planner. The idle check is then
  called only from the Planner.
- `fix`'s check of a chosen folder goes through a Planner verb, so `fix` stops rebuilding the Source folders by hand.
- The readiness wait's length comes from the hooks module.

### Record

- One module for everything foldaway has saved (glossary: **Record**). The database becomes its private adapter for
  reading, and the Mover's private adapter for the intent-record protocol.
- Reads answer questions in glossary words and return typed values (Move state, Run kind and Run state as enumerations):
  - the Receipts, newest first, with their facts (moved, put back, left alone by Skip reason with examples, needing
    review, resolved, unfinished, whether undoable);
  - a file's story by current or earlier path or by name (fix chains joined, put back by Run N, needs review,
    unfinished, failed), moved here from `why`;
  - the status facts (last Run, failed Moves worth showing, last error, Moves needing review, Backlog cutoff);
  - the Moves needing review and their paths (for holds);
  - whether a file is one foldaway moved, and by which Move;
  - the Run undo takes (latest undoable, or Run N), and whether a Run is an undo;
  - the Learned rules (all, enabled, added by a Run) and the Backlog cutoff.
- "What counts as moved" (done or undone) is defined once here.
- Skip reasons stay stored as their display text; no migration. Every match and parse of that text (the "move failed"
  match, the "words (detail)" split) happens only inside the Record.
- Small saves that never touch a file live here, next to the reads of the same facts: resolve a review, keep or clear the
  Backlog cutoff, add or switch a Learned rule, save or clear the last error. Each keeps today's Lock rules: resolve and
  Learned on/off take no Lock; the Backlog, Learned-rule add and last-error saves happen inside a locked Session, as today.
- No command touches the database directly.

### Mover

- Can only be made from a locked Session, so the Lock is held and Recovery has run by construction.
- Verbs: carry out a Plan; undo the latest undoable Run or Run N; fix one file into a folder; recover (called by the
  locked Session).
- Undo chooses its Run itself and reports "no such Run", "is an undo" and "nothing left to put back" as outcomes.
- `fix`'s put-back and "which Move it fixes" are worked out by the Mover from the Record, not by the command.
- Asks the Planner only where it re-checks; `recover` and `undo` need no Planner.
- One failure channel: an error before any file is touched, a report field after.
- The intent-record protocol (ADR 0001) and the exclusive rename (ADR 0002) are unchanged.

### Command groups

- **Looking** (unlocked Session): dry run, `why`, `unsorted`, `status`, `log`, `rules learned` (list).
- **Tidying** (locked Session): `run`, `run --backlog`, `undo`, `fix`, `start`.
- **Record edits** (unlocked Session): `review resolve`, `rules learned on/off`.
- `rules check` is a Rules-module call with no command-group module.
- Each command takes plain inputs and returns a report value. No output streams, no standard input, no exit status.
- Reports of changing commands carry the Recovery outcome.
- The timer Run's special order (take the Lock before reading the rules file; save unusable rules as the last error; the
  before-setup case that makes nothing) is kept inside the Run command.

### Questions

- `start` and `run --backlog`: a look call opens the locked Session and returns what the question needs (`start`: the
  setup-summary Plan; `run --backlog`: the saved cutoff). The answer is given to the same open Session, which saves it
  (and for `run --backlog` goes on to the Run). The Lock is held throughout, as today.
- `fix`: a look call (its own locked Session: Recovery, refuse if held for review, classify the file) returns where the
  file is and whether "from now on" may be offered, then lets the Lock go. A do call takes the look's result, the
  folder and the learn answer, opens a second locked Session, re-checks that the file and its place are unchanged,
  moves it and adds the Learned rule. "Changed while you answered" is an outcome.
- Checking for a terminal and reading answers is the CLI adapter's job.

### CLI adapter

- Parses arguments, calls the command groups, renders each report as today's exact text, and works out the exit status
  from the report facts, with today's rules in one place.
- Shows the macOS banner after a Run moved files, after the Lock is let go, as today.
- Asks the questions with today's line prompts and terminal check.
- Owns one text kit: one pluralising helper, one lowercasing helper, name folding moved out of the Planner's header, and
  the choice between escaping a path for printing and shortening it for a message escaped as a whole.

### Hooks module

- Reads every `FOLDAWAY_TEST_*` value once at start-up (readiness wait, assume a terminal, banner to a file, the
  `launchctl` stand-in, the fault Filesystem's settings) and hands each to the module that needs it. No other module
  calls getenv for hooks or carries a hooks `#ifdef`. An optimised build contains none of it, as today.

### Absorbed cleanups

- The run-safety helpers, the command-setup helpers and the mixed parts of the Learned-rules helpers are folded into the
  module whose concept they serve, then deleted.
- The unused Move-state type is used by the Record's typed reads.
- Small header grab-bags are split by concept where a move empties them.

### Build order

Session → Rules → Planner → Record → Mover → Looking, Record edits, Tidying → question flows. The hooks module and
cleanups land inside whichever step empties the old code. Rules and the Planner read Learned rules, holds and the
Backlog cutoff through today's database calls until the Record step switches them over. Until then the Session hands
out the raw database as a temporary step, which the last Record step removes. The first command-group step sets the
pattern (report, CLI rendering, exit status, seam tests) that the later ones follow. The in-process test fixture (a
temp home folder and a Session with the test Filesystem and Clock passed in) is built with the Session.

## Testing Decisions

- A good test checks behaviour a caller can see through a module's interface (the report, the files on disk, the Record
  after), never private steps or field layouts.
- **Main new seam: the three command groups.** Tests call Looking, Tidying and Record edits in-process and check
  report values, with a temp home folder, a real SQLite Record in it, and the existing test Filesystem and Clock adapters
  passed in through the Session.
- **Targeted module tests** only for behaviour awkward to reach through a command: the Session (Lock held means a quiet
  or loud refusal, Recovery runs first, read never creates), Rules (each purpose's missing-file policy, problem order,
  data-folder rules, Learned rules last), Planner (each purpose, the re-check), Record (typed reads, Skip-reason text
  matching, fix-chain stories).
- **Kept unchanged:** every exact-text binary test (they run the real program in a throwaway home and prove nothing
  changed), and the in-process Planner, rule-matcher and Mover tests.
- Prior art: the in-process Planner tests with a fake Filesystem and a fixed Clock; the Mover tests with a steered
  Filesystem and a real SQLite file; the Record read helper the binary tests use; the binary-test harness for
  everything end to end.
- Each ticket is built test-first at its module's interface, and the full suite (with sanitizers) passes before it
  closes.

## Out of Scope

- The TUI and the GUI themselves, and the choice of TUI library or GUI route.
- A machine-readable output mode (such as `--json`).
- Any change to what a command prints or returns, any new command, any new Skip reason.
- A schema migration (Skip reasons stay stored as text).
- The watcher, search by old path beyond what `why` does today, the menu-bar app, `dupes`.
- Changing the intent-record protocol, Recovery's rules, or the exclusive rename.
- The user validation session (ticket 17), which waits for the TUI and GUI (ADR 0007).

## Further Notes

- The candidate report from the architecture pass is in the OS temp folder, not the repo; this spec replaces it.
- Modules that passed the deletion test and stay as they are: the Mover's intent-record protocol, the Planner's inside
  (readiness, idle, collision naming), the idle check, the escaping helper, the Filesystem seam (four adapters), Clock,
  the Lock and the rule matcher.
- A long-lived TUI must open an unlocked Session per refresh and a locked Session per action; its data goes stale between
  refreshes.
