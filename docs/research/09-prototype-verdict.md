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
- **Design change (superseded by the Re-check below and ADR 0006; last-opened stays):** idle time = now − latest(date added, modified). Drop "last opened" from ADR 0005's idle rule and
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

## Re-check (run 2026-11-22, written 2026-11-24)

Same machine and prototype code as above (`prototype/feel-and-os`, files extracted with `git show` into a temp folder; the branch was
not checked out). Tags: CONFIRMED = observed in this re-check; UNVERIFIED = not observed or unclear. All test files, both
LaunchAgents and `~/foldaway-proto-brew` were removed afterwards.

### Results against the verdict

| # | Verdict said | Re-check found | Verdict |
|---|---|---|---|
| 1 | Date added works from a plain C binary; `cp -p`, `mv` give arrival time; `touch -t` leaves it alone. | CONFIRMED again (arrival time kept after `cp -p`, `touch -t 2020…` and `mv`). | Stands |
| 1 | No file in `~/Downloads` has `kMDItemLastUsedDate` (count 0); opened files "still showed null". | **15 files already had it** (dated Jun-Oct 2026). A new file opened in Preview showed `kMDItemLastUsedDate` equal to the open time (to the second) at the first poll, 30 s later, and the count went 15 to 16. | **Wrong** |
| 1 | Drop last-opened from the idle rule and the glossary. | Not justified by the evidence. The glossary's "(if the system knows) last opened" was right. | **Reverse** |
| 4 | 1,000 files via `stat` + `getattrlist` take about 10 ms. | About 15 ms (warm cache). | Stands |
| 5 | Receipt, `log --full`, `undo`, `fix` cases and the no-extension file work as designed. | CONFIRMED by running the script with piped answers. | Stands |
| 3 | A LaunchAgent on an unbundled binary can read `~/Downloads`; a permission prompt appeared on first access. | It read the folder (`entries=45`) with no prompt, because a grant from 2026-11-18 was still there, even though the binary was recompiled. After `tccutil reset SystemPolicyDownloadsFolder`, the same agent failed at once with `errno=1 (Operation not permitted)` and **no prompt appeared** (not on `bootstrap`, not on `kickstart -k`). The same binary run from the shell still worked. | Partly wrong |
| 2 | `osascript` banner shows from Terminal and from launchd. | Both banners appeared (reported by the user). The app name each was attributed to was not reported. | Stands; attribution UNVERIFIED |

### New findings

- **Last-opened is usable.** CONFIRMED for one new file opened in Preview. UNVERIFIED: other apps, files in other folders, files that are never opened (expected null), and how long Spotlight takes after a cold start. The idle rule can stay "latest of added, modified, and last opened if known".
- **A missing permission is silent.** CONFIRMED: from a LaunchAgent, a denied or reset Downloads permission gives EPERM and no prompt. `foldaway run` under the timer must record this as an error and `status` must show it. UNVERIFIED: how a user restores the permission for an unbundled binary (System Settings entry, Full Disk Access, or first run from a terminal), and whether a real Homebrew upgrade keeps it. The path-based grant surviving a recompile is a good sign, not proof.
- **Browser downloads leave a hidden temp file.** The browser reachable from the automation tools was **Brave**, not Chrome. CONFIRMED: while the download was unfinished, `~/Downloads` held `.com.brave.Browser.XXXXXX` (a dotfile, mode 600), already at full size (13,264 bytes) and already carrying `com.apple.quarantine`. When it finished it became the final name with the same added, birth and modified time as the temp file (the time the download started, not finished). The quarantine value changed from `0081;…;Brave;` to `0281;…;Brave;<uuid>`, and `kMDItemWhereFroms` appeared. So a readiness check cannot rely on `.crdownload` alone: also treat hidden `.com.<vendor>.<Browser>.*` names (Brave, and by the same pattern Chrome, UNVERIFIED), Safari's `.download` and Firefox's `.part` as unfinished (the last two from general knowledge, not tested here). Whether the quarantine value change is a reliable "finished" signal is a GUESS.
- **Idle time starts at download start, not finish.** CONFIRMED by the added time above. For a 24-hour idle rule this is harmless.
- The download sat unfinished for a while before completing. Why is UNVERIFIED (a browser prompt is suspected).
- Process notes: `cc` is a shell alias for `claude` on this machine, so the verdict's `cc -o …` commands fail; use `clang`. macOS has no `timeout` command.

### Not tested

Focus mode with notifications; which app the banners are attributed to; a real `brew services` install or upgrade; Chrome's own temp file name; Safari and Firefox.

### Next steps (replaces the "Design change" for last-opened in section 1)

1. `/clear`, then `/grill-with-docs`. Decide: (a) keep last-opened in the idle rule, then update `GLOSSARY.md` and ADR 0005's "unverified" line to match; (b) whether `Rule.min_age_days` stays or becomes a per-rule idle time (the glossary says "24 hours unless a rule says otherwise"); (c) whether a learned rule survives `undo` of the `fix` Run; (d) the unfinished-download name list above; (e) what `status` shows for EPERM.
2. `/to-spec`, then `/to-tickets` in the same window. Tickets 01 and 02 are built and stay. Rewrite 03-18 for idle files, the Receipt, `fix`, `start`, the Backlog and the 30-minute timer; ticket 17 runs `foldaway run` on the timer, not `watch`, and `watch` (14-16) stays stretch.
3. Ticket 04 (leave unfinished downloads alone) takes the temp-name list and the quarantine finding as its test cases.
4. Then `/implement` per ticket, blockers first, with `/clear` between tickets.
