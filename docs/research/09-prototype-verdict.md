# Prototype verdict: system checks and Receipt/fix feel

Date: 2026-11-18. Machine: macOS 26.6.2 (Darwin 25.6). Code: branch `prototype/feel-and-os` (commit `0c8d8da`, never
merged; kept as a primary source). Tags: CONFIRMED = observed in this prototype; UNVERIFIED = not observed or unclear.

## 1. Last-opened and date-added data

- CONFIRMED: `getattrlist` with `ATTR_CMN_ADDEDTIME` works from a plain C binary (`prototype/PROTOTYPE_addedtime.c`).
  It records when a file arrived in the folder: `cp`, `cp -p` (old modified date kept), and `mv` from another folder
  all gave "added = arrival time". `touch -t` changes modified and birth time but not added.
- CONFIRMED: no file in `~/Downloads` has `kMDItemLastUsedDate` (`mdfind` count 0). Files opened with Preview and
  `open` still showed null. New files were not Spotlight-indexed at all within about a minute.
- UNVERIFIED: a file downloaded by a browser (the sandbox had no network). Expect the same attribute to work.
- **Design change:** idle time = now − latest(date added, modified). Drop "last opened" from ADR 0005's idle rule and
  from the glossary. No Spotlight dependency.

## 2. Notifications

- CONFIRMED: `osascript -e 'display notification …'` shows a banner from Terminal and from a launchd job.
- UNVERIFIED: which app name the banner is attributed to (the title was set by us; from launchd it was reported as
  "osascript", possibly also "listdl"). Not checked: behaviour when Focus mode is on or notifications are off.
- **Design change:** keep notifications in v0.1 as count-only, best effort, with `status` and `log` as the source of
  truth. Never depend on one being seen.

## 3. launchd and permissions

- CONFIRMED: a LaunchAgent running an unbundled binary read `~/Downloads` (52 entries, exit 0).
- CONFIRMED: a permission prompt appeared on first access. UNVERIFIED: the name it showed.
- CONFIRMED: after the `opt/` symlink moved from Cellar `0.1` to `0.2`, the same plist path still ran.
- UNVERIFIED: whether the grant survives a real Homebrew upgrade (a changed binary may be a new TCC identity), and what
  a denied grant looks like.
- **Design change:** the service plist must point at the `opt/` path (the Homebrew `service do` block does this).
  `foldaway start` tells the user a Downloads permission prompt will appear once. A denied or missing grant
  (EPERM on the Source folder) must show in `status` as the last error.

## 4. Scan cost

- CONFIRMED: `stat` plus `getattrlist` over 1,000 files took about 10 ms (warm cache). A 30-minute timer is no concern.

## 5. Receipt and fix feel (`prototype/PROTOTYPE_receipt.py`)

- CONFIRMED (user ran it): the grouped Receipt, `log --full`, and `undo` read well at 8 files; at 200 files the
  "+N more" grouping stays short. Receipt layout and wording stay as in the handoff.
- CONFIRMED: `fix` cases (a) foldaway's own move, (b) still in a Source folder, (c) moved by someone else (refused,
  nothing recorded), and a file with no extension (moved, no learned-rule question) all work as designed.
- Finding A: a learned rule for an extension that a hand-written Rule already covers can never fire (hand-written Rules
  win ties). **Decision:** `fix` skips the learned-rule question when a hand-written Rule covers that extension and
  says so: "Your rules.toml sends .pdf to PDFs. Edit it to change that." Learned rules only cover extensions no Rule
  covers.
- Finding B: undoing a `fix` Run returns the file to where foldaway first found it, so a later Run may move it again.
  **Decision:** keep this; undo means "as if that Run never happened".
- Smaller: prompts need a terminal, so `fix` and `start` without one must print a clean error. Say "1 file", not
  "1 files". The learned rule stays after `undo` of the fix Run (still to decide in the spec).
