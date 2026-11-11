# Tidemark

A macOS command-line sorter that moves new files from watched folders into destination folders by user-written rules, remembers every move, and can explain, search, and undo them.

## Language

**Source folder**:
A folder the sorter watches. Only files directly inside it are considered.
_Avoid_: Watch folder, input directory

**Rule**:
A named instruction saying which files go to which destination folder. The first matching rule in file order wins.
_Avoid_: Filter, pattern

**Run**:
One pass of the sorter that changes files, either a sort run or an undo run, and either running, finished, or interrupted. A dry run is not a run.
_Avoid_: Job, batch, session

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
The state of a Move whose outcome cannot be determined; nothing is changed until a person looks. A person can mark it resolved, which never touches files.
_Avoid_: Error, conflict

**Settled file**:
A file judged finished downloading, so it is safe to sort.
_Avoid_: Stable file, complete file

**Skip reason**:
The stated reason a file was left alone: still downloading, no matching rule, excluded, name collision unresolved, wrong kind of item, or different disk.
_Avoid_: Ignore reason

**Search history**:
Finding a file by its current or any earlier path.
_Avoid_: Time travel, version history

**Checkpoint**:
The saved position in the system's folder-change stream, from which a restarted watcher catches up.
_Avoid_: Cursor, bookmark, tidemark (the product name; never use it for this)
