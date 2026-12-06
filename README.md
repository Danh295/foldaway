# foldaway

foldaway tidies your Downloads once you're done with them, shows you what it moved, and puts anything back.

It is a command-line tool for macOS. Rules in a small text file say which files go where. foldaway moves a file only
once it has sat **idle** for a while (24 hours by default), so it never takes a file you are still using. Every Run
that moves files leaves a **Receipt**, `undo` puts a Run's files back, and `fix` repairs one wrong move.

![foldaway tidies a test Downloads folder, shows the Receipt with "foldaway log", puts the files back with "foldaway undo", then moves todo.txt with "foldaway fix" and learns a rule for .txt files](docs/demo.gif)

The recording was made in a throwaway home folder, with `idle_hours = 0` so files move at once. To re-record it, run
`vhs docs/demo.tape` (see the top of that file).

- [What it promises](#what-it-promises)
- [Install](#install)
- [First-time setup](#first-time-setup-foldaway-start)
- [The rules file](#the-rules-file)
- [Commands](#commands)
- [Run it on a timer](#run-it-on-a-timer)
- [The Downloads permission](#the-downloads-permission)
- [Files](#files)
- [Build from source](#build-from-source)
- [License](#license)

## What it promises

- **Never deletes.** foldaway only renames files into folders. It makes missing destination folders and never removes
  them.
- **Never overwrites.** If a name is taken it adds a counter: `photo (2).png`. On a Mac disk, `Photo.png` and
  `photo.png` count as the same name.
- **Same disk only.** A move that would cross to another disk is skipped and the reason is shown. It never copies and
  deletes.
- **Skips unfinished downloads.** Names ending in `.crdownload`, `.download`, `.part`, `.partial` or `.tmp` are left
  alone (including Safari's `.download` folder), and so is a file whose size or modified time changes while it is
  being checked.
- **Says "needs review" instead of guessing.** If foldaway stopped mid-move and cannot tell what happened, it leaves
  the file alone and lists the move in `foldaway status` until you look.
- **Only files directly inside a Source folder** are considered. Folders, links and apps are left alone.

## Install

With Homebrew (v0.1.0 is the current release):

```
brew install danh295/foldaway/foldaway
foldaway start
brew services start foldaway
```

The first line taps [`Danh295/homebrew-foldaway`](https://github.com/Danh295/homebrew-foldaway) and trusts only this
formula, which Homebrew asks for before installing from a tap it does not run itself. Homebrew builds foldaway from
source, installing CMake for the build if you don't have it. The last line starts the [timer](#run-it-on-a-timer).

To install without Homebrew, [build from source](#build-from-source) and put `build-release/foldaway` somewhere on
your `PATH` (there is no timer then).

## First-time setup: `foldaway start`

`start` creates the default rules file if there is none, shows what would move (nothing moves yet), and asks one
question: what to do with the **Backlog**, the idle files already in your Downloads.

```
$ foldaway start
Created a default rules file at /Users/you/.config/foldaway/rules.toml
What foldaway would do now (a dry run: nothing has moved):
Source folder ~/Downloads
  1 item left alone: still downloading
  1 item left alone: no matching rule
  2 items left alone: not idle yet
The Backlog is the files already in your Source folders and idle now. foldaway can tidy them like any other file, or leave them alone for good. Files not idle yet, and files that arrive from now on, are tidied either way.
Tidy the Backlog? [y/N] n
The Backlog is left alone for good: files already there and idle now are never moved. "foldaway run --backlog" asks again.
To tidy every 30 minutes, start the timer (foldaway never starts it for you):
  brew services start foldaway
macOS will ask once whether foldaway may use your Downloads folder. Allow it, or the timer cannot tidy Downloads ("foldaway status" then shows the error).
```

`start` never replaces an existing rules file. Answering Yes means the next Run tidies the Backlog too.

## The rules file

The rules live in `~/.config/foldaway/rules.toml` (TOML). Each `[[rule]]` has a name and a destination, plus
conditions. The first Rule that matches a file, in the order written, wins.

```toml
sources = ["~/Downloads"]   # folders to tidy; this is the default
idle_hours = 24             # how long a file must sit idle before it moves; 24 if left out

[[rule]]
name = "Installers"
destination = "~/Downloads/Installers"
extensions = ["dmg", "pkg"]
idle_hours = 168            # this Rule waits a week

[[rule]]
name = "Invoices"
destination = "~/Documents/Invoices"
name_glob = "*invoice*"
extensions = ["pdf"]

[[rule]]
name = "PDFs"
destination = "~/Downloads/PDFs"
extensions = ["pdf"]

[[rule]]
name = "Images"
destination = "~/Downloads/Images"
extensions = ["jpg", "jpeg", "png", "gif", "heic", "webp"]
```

| Field            | Meaning                                                                        |
| ---------------- | ------------------------------------------------------------------------------ |
| `name`           | Required, different for every Rule. Receipts and `why` use it.                 |
| `destination`    | Required. An absolute path or one starting with `~/`. `..` is not allowed.     |
| `extensions`     | Optional. Matches if the file's extension is any of these (no dot, any case).  |
| `name_glob`      | Optional. A name pattern such as `"*invoice*"`.                                |
| `min_size_bytes` | Optional. The file is at least this big.                                       |
| `max_size_bytes` | Optional. The file is at most this big.                                        |
| `idle_hours`     | Optional. This Rule's own idle time; otherwise the top-level `idle_hours`.     |

A Rule with no conditions matches every file, so put it last.

**Idle time.** A file is idle once the latest of when it was added to the folder, last changed and (if macOS knows)
last opened is at least `idle_hours` ago. The idle check happens after a Rule matches, so a matching file that is not
idle yet waits for its Rule; it does not fall through to a later one. `idle_hours = 0` moves a file as soon as it has
finished downloading.

Check the file at any time. Every mistake is reported with its line, and unknown fields are rejected:

```
$ foldaway rules check
Rules file /Users/you/.config/foldaway/rules.toml is valid: 4 Rules
Source folder: /Users/you/Downloads
```

## Commands

The examples below were made in a test folder with the rules file above, changed to `idle_hours = 0` so that freshly
made files move at once.

| Command                        | What it does                                                           |
| ------------------------------ | ---------------------------------------------------------------------- |
| `foldaway start`               | First-time setup (above).                                              |
| `foldaway run`                 | Tidy now. Never asks a question.                                       |
| `foldaway run --dry-run`       | Show what would happen. Changes nothing and records nothing.           |
| `foldaway run --backlog`       | Ask the Backlog question again.                                        |
| `foldaway log [--full]`        | List Receipts, newest first.                                           |
| `foldaway undo [--run N]`      | Put back the files of the last Run that moved files, or of Run N.      |
| `foldaway fix <file>`          | Move one file where it should have gone, and maybe learn from it.      |
| `foldaway why <file>`          | Which Rule moved a file, or why it was left alone.                     |
| `foldaway status`              | The timer, the last Run, the last error, and moves that need review.   |
| `foldaway unsorted`            | List files no Rule matches.                                            |
| `foldaway rules check`         | Check the rules file.                                                  |
| `foldaway rules learned`       | List Learned rules; `rules learned off <id>` / `on <id>` switches one. |
| `foldaway review resolve <id>` | Mark a needs-review move resolved. Touches no file.                    |

### `run` and `run --dry-run`

The dry run prints every file, the Rule that matched and where it would go, or why it would be left alone:

```
$ foldaway run --dry-run
Dry run: nothing is moved and nothing is recorded.
Source folder ~/Downloads
  Zoom.pkg: left alone, not idle yet (7 days left, counted from when it was last changed) (Rule "Installers")
  big.zip.part: left alone, still downloading
  lecture-notes.pdf -> ~/Downloads/PDFs/lecture-notes.pdf (Rule "PDFs")
  march-invoice.pdf -> ~/Documents/Invoices/march-invoice.pdf (Rule "Invoices")
  photo.png -> ~/Downloads/Images/photo.png (Rule "Images")
  todo.txt: left alone, no matching rule
3 files would move; 3 items left alone.
```

`foldaway run` looks at the folder again rather than reusing the dry run, prints the same kind of list, then where to find the Receipt:

```
$ foldaway run
...
Moved 3 files; 3 items left alone.
Receipt saved: "foldaway log" shows it; "foldaway undo --run 1" puts these files back.
```

A Run that moves nothing leaves no record. Only one command that changes files can run at a time; others refuse with a
message, and a timer run skips quietly.

### `log` and the Receipt

A Receipt says what moved and where, what was left alone and why, and how to undo it. `log` groups files by Rule so a
big Run stays short; `log --full` lists every file with its old and new path.

```
$ foldaway log
Run 1, sort, 2026-12-03 23:03: moved 3 files, left 3 items alone
  Rule "PDFs", 1 file to ~/Downloads/PDFs:
    lecture-notes.pdf
  Rule "Invoices", 1 file to ~/Documents/Invoices:
    march-invoice.pdf
  Rule "Images", 1 file to ~/Downloads/Images:
    photo.png
  Left alone:
    not idle yet: 1 (Zoom.pkg (7 days left, counted from when it was last changed))
    still downloading: 1 (big.zip.part)
    no matching rule: 1 (todo.txt)
  Undo: foldaway undo --run 1
```

After a Run that moved files, foldaway also tries to show a macOS notification with the count. Nothing depends on it;
`log` and `status` are the record.

### `undo`

`undo` puts back the files of the most recent Run that moved files; `undo --run N` picks one. The undo is recorded as a
Run of its own. A file that changed since it was moved, or whose old name is now taken, is left where it is and
reported; the rest still go back. Running `undo` again reaches the Run before. Right after Run 1 above:

```
$ foldaway undo
  ~/Downloads/PDFs/lecture-notes.pdf -> ~/Downloads/lecture-notes.pdf
  ~/Documents/Invoices/march-invoice.pdf -> ~/Downloads/march-invoice.pdf
  ~/Downloads/Images/photo.png -> ~/Downloads/photo.png
Put back 3 files from Run 1.
Recorded as Run 2: "foldaway log" shows it.
```

### `fix` and Learned rules

`fix <file>` moves one file to the folder you type. It works on a file foldaway moved and on one still in a Source
folder, and refuses a file someone else moved. The fix is its own Run with a Receipt, so `undo` reverses it too.

If no Rule in your rules file covers the file's extension, `fix` offers to remember the choice as a **Learned rule**:

```
$ foldaway fix ~/Downloads/todo.txt
todo.txt is in the Source folder ~/Downloads.
Where should it go? Type a folder starting with / or ~/ (nothing cancels): ~/Documents/Notes
From now on, move .txt files to ~/Documents/Notes? [y/N] y
Moved ~/Downloads/todo.txt -> ~/Documents/Notes/todo.txt
Added Learned rule 1 (.txt -> ~/Documents/Notes): from now on, idle .txt files that no Rule in your rules file matches go there. "foldaway rules learned" lists Learned rules.
Receipt saved: "foldaway log" shows it; "foldaway undo --run 2" puts it back where foldaway first found it.
```

If your rules file already covers the extension, `fix` moves the file and tells you to edit the rules file instead:

```
Your rules.toml sends .pdf to PDFs. Edit it to change that.
```

Learned rules live in foldaway's database, never in your rules file. They come after your own Rules, use the top-level
`idle_hours`, and stay after you undo the fix that made them (undo never changes rules):

```
$ foldaway rules learned
1  on   .txt -> ~/Documents/Notes  (added by Run 2)
Learned rules come after the Rules in your rules file and use its top-level idle_hours. Turn one off with "foldaway rules learned off <id>".
$ foldaway rules learned off 1
Learned rule 1 (.txt -> ~/Documents/Notes) is now off.
```

`fix`, `start` and `run --backlog` ask questions, so they need a terminal; without one they print an error and change
nothing.

### `why`

`why` takes a path or a bare file name, current or from before the move:

```
$ foldaway why lecture-notes.pdf
Moved by foldaway:
  Run 1, 2026-12-03 23:03: ~/Downloads/lecture-notes.pdf -> ~/Downloads/PDFs/lecture-notes.pdf (Rule "PDFs")
$ foldaway why todo.txt
Now in Source folder ~/Downloads:
  todo.txt: left alone, no matching rule
```

### `status`

```
$ foldaway status
Timer: not loaded, so nothing is tidied unless you run "foldaway run". Start it with "brew services start foldaway".
Last Run: Run 3, fix, 2026-12-03 23:03, moved 1 file
Last error: none
Needs review: none
```

With the timer running, the first line reads `Timer: loaded (the Homebrew service sh.brew.foldaway runs foldaway every
30 minutes)`. If a move needs review, `status` (and the Receipt in `log`) lists it with the exact
`foldaway review resolve <id>` command; once you have looked, that command closes it without touching any file.

## Run it on a timer

When foldaway is installed with Homebrew, a `brew services` job runs `foldaway run` every 30 minutes. foldaway never
starts or stops it for you.

```
brew services start foldaway   # start the timer
brew services stop foldaway    # stop it
```

A timer run prints the Receipt when it moves files and the problem when one happens, into
`$(brew --prefix)/var/log/foldaway.log`, so that file is a plain history of what the timer did. `foldaway status` also
shows the last problem.

A build from source has no timer: `start` and `status` still mention `brew services`, which only works for the
Homebrew install. Run `foldaway run` yourself when you want to tidy.

## The Downloads permission

macOS guards `~/Downloads`. The first time foldaway reads it, macOS asks once whether to allow it. If access is denied
(or later reset), nothing moves, and the error is saved instead of being mistaken for an empty folder:

```
$ foldaway status
...
Last error, 2026-12-03 22:58:
  Source folder ~/Downloads cannot be read: Operation not permitted. macOS has not given foldaway access to it. Try running "foldaway run" once in a terminal, or grant access in System Settings > Privacy & Security
```

As `status` says, try running `foldaway run` once in a terminal, or grant access in System Settings > Privacy &
Security. The next Run that can read the folder clears the error.

## Files

- Rules: `~/.config/foldaway/rules.toml`
- Database (Runs, Moves, Learned rules, the last error): `~/Library/Application Support/Foldaway/`

## Build from source

Needs macOS with Apple clang and CMake 3.28 or newer. Dependencies are fetched at pinned versions on the first
configure.

```
git clone https://github.com/Danh295/foldaway.git
cd foldaway
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release -j 8
./build-release/foldaway --version
```

To work on foldaway, build in a separate folder without optimisation and with sanitizers, then run the tests. The tests run the real
`foldaway` binary in a throwaway home folder, so they never touch your files.

```
cmake -S . -B build -DFOLDAWAY_SANITIZE=ON && cmake --build build -j 8
ctest --test-dir build --output-on-failure
./build/tests/foldaway_tests --gtest_filter='Cli.NoArguments*'   # one test
```

A `Release` build has no tests and no test hooks. The design notes are in `docs/adr/` and `GLOSSARY.md`.

## License

MIT. See [LICENSE](LICENSE).
