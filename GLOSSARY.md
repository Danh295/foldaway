# Foldaway

A macOS command-line tool that tidies a Downloads folder: it moves files you are done with into destination folders by rules, gives a receipt for every run, and can undo and explain each move.

## Language

**Source folder**:
A folder foldaway tidies. Only files directly inside it are considered.
_Avoid_: Watch folder, input directory

**Rule**:
A named instruction saying which files go to which destination folder. The first matching rule in file order wins.
_Avoid_: Filter, pattern

**Run**:
One pass of the tool that changes files, either a sort run or an undo run, and either running, finished, or interrupted. A dry run is not a run, and a pass that moves nothing leaves no record.
_Avoid_: Job, batch, sweep, session (that word belongs to the Session, which is not a Run)

**Plan**:
The list of decisions a run is about to carry out, each with its rule or skip reason. The dry run prints it.
_Avoid_: Preview, simulation

**Move**:
One file's relocation within a run, from an original path to a destination path. It has a state: planned, done, failed, needs-review, or undone.
_Avoid_: Operation, transaction, log entry

**Intent record**:
A Move in the planned state, saved before the file is touched.
_Avoid_: Write-ahead log, pending row

**File identity**:
What marks a file as the same one across a restart: its disk, inode, size, and modified time. A path alone is not identity.
_Avoid_: File ID, fingerprint

**Undo**:
A new run that moves files back along the reverse of an earlier sort run's done Moves, skipping any that changed or whose original path is now taken.
_Avoid_: Rollback, revert, version control

**Recovery**:
The step at startup that compares unfinished Moves with where the files really are, and finishes the record or flags it.
_Avoid_: Reconcile, repair

**Needs review**:
The state of a Move whose outcome cannot be determined; nothing is changed until a person looks, so a Run leaves alone any file at either of its paths. A person can mark it resolved (`review resolve`), which never touches files and lifts that hold. Resolving an undo's reverse Move makes the Move it was putting back undoable again; resolving a sort Run's Move does not make it undoable, as it was never recorded as moved.
_Avoid_: Error, conflict

**Settled file**:
A file judged finished downloading, so it is safe to sort. A file is not settled if its name ends in `.crdownload`, `.download`, `.part`, `.partial` or `.tmp`, or is a hidden `.com.<vendor>.<Browser>.*` file (the list lives in one place in the code). Not the same as an idle file.
_Avoid_: Stable file, complete file

**Idle file**:
A file you have probably finished with: the latest of when it was added, last changed and (if the system knows) last opened is at least the idle time ago. A file that was never opened has no last-opened date and is judged on the other two. Only idle files are moved. The idle time is checked after a rule matches, so a file that matches a rule but is not idle yet waits; it does not fall through to a later rule.
_Avoid_: Old file, stale file

**Idle time**:
How long a file must sit idle before it is moved, in whole hours (`idle_hours`). A rule's own `idle_hours` wins, then the top-level `idle_hours` in the rules file, then 24. A learned rule uses the top-level value.
_Avoid_: Age, min age, delay

**Receipt**:
The record of one run: what moved and where, what was left alone and why, and how to undo it.
_Avoid_: Report, summary, notification

**Learned rule**:
A rule foldaway adds because you moved a file by hand with `fix` and said yes to "from now on". It lives in the database, never in the rules file, loses ties to your own rules, and can be turned off. It stays after `undo` of the `fix` Run that created it.
_Avoid_: Suggestion, proposal, auto-rule

**Unsorted file**:
A file no rule matches. It is left where it is and listed.
_Avoid_: Unmatched file, orphan

**Backlog**:
The files already in a Source folder, and idle, when setup first runs. You choose once to tidy them or leave them alone for good. Answering No saves the Backlog cutoff time; whether a file was idle then is worked out on each Run from its matching Rule's current idle time, so editing `idle_hours` after setup moves the Backlog's boundary.
_Avoid_: Existing files, legacy files

**Skip reason**:
The stated reason a file was left alone: still downloading, not idle yet (with the time left), date is in the future (not moved while it is, unless the idle time is 0), file cannot be read, no matching rule, excluded (Finder's own files such as `.DS_Store`, `.localized` and `Icon\r`), name collision unresolved, wrong kind of item, different disk, already in its destination folder, destination is not a folder, destination is foldaway's own data folder, destination cannot be checked (foldaway may not look at the destination folder or inside it, so it cannot tell its disk or which names are taken), destination is a Source folder (another Source folder reached by another spelling or a link), needs review (the item is at the original or destination path of a needs-review Move not yet resolved, so it may be that Move's file), in the Backlog (already idle at the Backlog cutoff saved when setup's question was answered No; `run --backlog` asks again), or no permission to read the Source folder. Only the check just before a move can also give: folder changed since planning (the Source or destination folder was replaced, or a destination folder appeared that this Run did not make), or move failed (the system refused the rename, with its words).
_Avoid_: Ignore reason

**Record**:
Everything foldaway has saved: Runs and their Moves, Receipts, Learned rules, the Backlog cutoff and the last error.
_Avoid_: History, log, journal

**Session**:
The only way a command reaches the Record, for as long as the command lasts. A locked Session holds the Lock (the one file-changing command at a time) and runs Recovery before anything else; an unlocked Session takes no Lock and never creates anything, so it only looks or makes a small save that touches no file (resolving a review, switching a Learned rule). A Session is not a Run: a Run is what a locked Session may carry out and leave a Receipt for, and many Sessions (every look, every `status`) make no Run at all.
_Avoid_: Connection, context, transaction

**Search history**:
Finding a file by its current or any earlier path. The only meaning of "history" here; what foldaway has saved is the Record.
_Avoid_: Time travel, version history

**Checkpoint**:
The saved position in the system's folder-change stream, from which a restarted watcher catches up. Stretch goal only.
_Avoid_: Cursor, bookmark, foldaway (the product name; never use it for this)
