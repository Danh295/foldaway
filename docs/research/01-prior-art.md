# File organizer prior art

Research date: **2026-11-06**. Scope: the requested established organizers, duplicate tooling relevant to `dupes`, and selected AI organizers found through primary-source searches.

## Key takeaways

- **Undo is established prior art:** Hazel 6 reverses moves and renames; AI File Sorter persists a last-run undo plan and skips conflicts/changes. Neither feature alone differentiates this project. [Hazel manual](https://www.noodlesoft.com/manual/hazel/work-with-folders-rules/manage-rules/revert-a-file/), [AI File Sorter](https://github.com/hyperfield/ai-file-sorter#using-dry-run-and-undo)
- **Rules, simulation, and duplicates are also established:** organize provides YAML configuration, `sim`, conflict handling, and duplicate filtering. [Official repository](https://github.com/tfeldmann/organize)
- **C++20 + macOS + SQLite is not a unique stack:** AI File Sorter already documents C++20/Qt6 and SQLite; its database serves categorization rather than demonstrating a general file-search product. [Requirements](https://github.com/hyperfield/ai-file-sorter#requirements), [Persistence explanation](https://github.com/hyperfield/ai-file-sorter/issues/120)
- **Watching + download stability + undo already coexist:** Desktop Janitor documents these alongside a SQLite move ledger. Its actual reliability and release history remain **UNVERIFIED**. [Repository](https://github.com/electleaf/Desktop-Janitor)
- **There is direct demand for prescribed destinations:** AI File Sorter users request extension rules and guidance that preserves an existing taxonomy. Its maintainer is actively addressing this, so the opportunity is moving. [Issue #102](https://github.com/hyperfield/ai-file-sorter/issues/102), [Issue #115](https://github.com/hyperfield/ai-file-sorter/issues/115)
- **Best positioning, an inference:** a small deterministic macOS CLI connecting rule explanations, historical/current paths, indexed retrieval, report-only duplicates, and conflict-safe undo. This combines capabilities that the inspected products document separately; market-wide uniqueness is **UNVERIFIED**. [organize CLI](https://tfeldmann.github.io/organize/), [Hazel recovery](https://www.noodlesoft.com/manual/hazel/work-with-folders-rules/manage-rules/revert-a-file/)
- **For the supplied 25-hour C++20 budget, prioritize proving safety over adding AI.** This is a scope recommendation, supported by existing AI competition and explicit user requests for trustworthy previews, operation records, and undo. [TidyMind discussion](https://www.reddit.com/r/macapps/comments/1wj0sx2/tidymind_ondevice_ai_file_organizer_for_mac_plans/), [Downloads Organiser discussion](https://www.reddit.com/r/macapps/comments/1ve8xzv/downloads_organiser_organise_my_mess/)

## Evidence and interpretation

- Features below are **documented behavior**, not results of running the software. Safety guarantees, crash recovery, and filesystem race handling were not independently tested.
- **UNVERIFIED** means this investigation could not establish the fact. In particular, an undocumented index or undo command is not proof of absence. “Index” distinguishes a searchable file catalog from a processing cache, hash cache, or action log.
- Activity means the latest release or top commit **visible in the retrieved primary page**, not a guarantee of the live repository head. Some commit pages were cached weeks/months earlier; a definitive latest-as-of-today claim is **UNVERIFIED** where indicated. A recent issue is community activity, not a code release.
- Prices are the quoted storefront/developer amounts, not currency conversions or tax-inclusive Canadian checkout quotes. For free source projects, “free” does not imply free hosted inference or hardware.

## Established organizers

### Hazel — macOS GUI automation

- **Behavior and rules:** watches selected folders and Smart Folders; GUI conditions/actions cover metadata, contents, moving, renaming, tagging, scripts, and more. Rules attach to a folder. [Folders and rules](https://www.noodlesoft.com/manual/hazel/hazel-basics/about-folders-rules/)
- **Triggers:** background file events, time-dependent/scheduled rules, and manual execution. Its release notes describe an event/prediction engine with exceptional polling. [Release notes](https://www.noodlesoft.com/release_notes), [Manual execution](https://www.noodlesoft.com/manual/hazel/work-with-folders-rules/manage-rules/run-rules-manually/)
- **Safety:** rule preview tests conditions without executing actions. Hazel 6 Revert covers Move, Rename, Sort into subfolder, and several metadata/archive operations, but excludes Copy, Sync, Upload, and external automations. It is not a blanket rollback of arbitrary workflows. [Preview](https://www.noodlesoft.com/manual/hazel/work-with-folders-rules/create-edit-rules/preview-a-rule/), [Revert](https://www.noodlesoft.com/manual/hazel/work-with-folders-rules/manage-rules/revert-a-file/)
- **Search/index:** searchable diagnostic logs and rule status are documented; a standalone persistent file-catalog/FTS query interface is **UNVERIFIED**. Smart Folder support should not be confused with Hazel owning a replacement search engine. [Troubleshooting](https://www.noodlesoft.com/manual/hazel/work-with-folders-rules/manage-rules/troubleshoot-rules/), [Smart Folders](https://www.noodlesoft.com/manual/hazel/work-with-folders-rules/manage-folders/)
- **Stack/license/price:** implementation language **UNVERIFIED**; commercial licensed application, $42 USD single user / $65 family, no subscription, upgrades from earlier majors $20. [Vendor FAQ](https://www.noodlesoft.com/kb/hazel-6-faq/)
- **Activity:** latest listed release **6.1.2, 2026-02-18**; proprietary source commit date **UNVERIFIED**. [Release notes](https://www.noodlesoft.com/release_notes)

### organize — tfeldmann, cross-platform CLI

- **Behavior/rules:** Python, MIT, free source; YAML or JSON rules specify locations, filters, and actions. Supports metadata/content extraction, scripts, and duplicates. [Repository](https://github.com/tfeldmann/organize), [Rule format](https://tfeldmann.github.io/organize/rules/)
- **Triggers:** manual `organize run`; external scheduling/watching can invoke it. The native CLI lists no watch command, and the maintainer's still-open watch request describes external tools such as `fswatch`. [CLI reference](https://tfeldmann.github.io/organize/), [Issue #18](https://github.com/tfeldmann/organize/issues/18)
- **Safety:** `organize sim` previews operations. Move/copy conflict modes include rename, skip, overwrite, and trash; destructive delete is explicitly unrecoverable. Thus safe configurations are possible, but never-delete/never-overwrite are not universal product invariants. A persistent built-in undo command is **UNVERIFIED**. [Actions and source](https://tfeldmann.github.io/organize/actions/), [CLI](https://tfeldmann.github.io/organize/)
- **Search/index:** duplicate detection is verified; persistent general-purpose catalog/FTS search is **UNVERIFIED** in the documented command set. [Features](https://github.com/tfeldmann/organize), [Commands](https://tfeldmann.github.io/organize/)
- **Activity:** latest listed release **v3.3.0, 2024-11-25**; top retrieved main commit **2026-03-15**, `36a5457`. Definitive current head **UNVERIFIED**. [Releases](https://github.com/tfeldmann/organize/releases), [History](https://github.com/tfeldmann/organize/commits/main/)

### Maid — formerly benjaminoakes/maid, now maid/maid

- **Behavior/rules:** Ruby DSL in `~/.maid/rules.rb`; CLI cleanup with helpers for moving, metadata, and trash. Ruby, GPLv2; source is available without a purchase gate. README explicitly says it does not overwrite and logs actions. [README](https://raw.githubusercontent.com/maid/maid/master/README.md), [Repository](https://github.com/maid/maid)
- **Triggers:** manual `maid clean`, cron, or `maid daemon` with `watch`/`repeat` blocks; README names fsevent/inotify support. [Automation instructions](https://raw.githubusercontent.com/maid/maid/master/README.md)
- **Safety:** `--dry-run`/`--noop`, non-overwriting behavior, and `~/.maid/maid.log`; trash is an available action. Persistent move rollback and a crash-recovery guarantee are **UNVERIFIED**. [README](https://raw.githubusercontent.com/maid/maid/master/README.md)
- **Search/index:** persistent catalog, FTS query command, and integrated duplicate index **UNVERIFIED** in the inspected user documentation. [Documentation entry point](https://github.com/maid/maid)
- **Activity:** latest listed release **v0.12.0, 2026-10-17**, dropping Ruby 3.2 support. Do not label Maid abandoned based on older summaries. Latest source commit beyond that release **UNVERIFIED**. [Releases](https://github.com/maid/maid/releases)

### DropIt — Windows, dropitproject.com

- **Behavior/triggers/rules:** drag files onto a floating target, use SendTo/CLI, or scan monitored folders at a configured interval. GUI associations map filters (name, path, size, date, content, regex) to actions, grouped into profiles. Its “monitoring” is documented as interval scanning. [Official site](https://www.dropitproject.com/), [Rule syntax](https://www.dropitproject.com/dokuwiki/doku.php?id=dictionary)
- **Safety/search:** optional activity log; actions include direct deletion, secure erasure, and Recycle Bin. Persistent undo and a searchable catalog are **UNVERIFIED**. Exported file lists are not evidence of a live search index. [Actions and features](https://www.dropitproject.com/)
- **Stack/license/price/activity:** AutoIt source; free, GPL (exact GPL version **UNVERIFIED** here). Official site still lists **v8.5.1** and date **`10/02/2018`**, preserved literally because date ordering is ambiguous. Latest source commit **UNVERIFIED**. [Source download, license, and version](https://www.dropitproject.com/)

### File Juggler — Windows GUI automation

- **Behavior/rules:** GUI if/then rules, folder monitors, content/date/name conditions and variables; moves, copies, renames, deletes, extracts, and runs commands. [Introduction](https://www.filejuggler.com/documentation/introduction-to-file-juggler/), [Actions](https://www.filejuggler.com/documentation/actions/)
- **Triggers:** Windows change notifications; startup catch-up scans; periodic scanning for network locations and some rescan cases. Rules run in listed order. [Processing model](https://www.filejuggler.com/documentation/introduction-to-file-juggler/)
- **Safety/index:** preview and a searchable operation log are documented. Deletion is supported; persistent automatic undo and a general catalog/FTS interface are **UNVERIFIED**. A searchable log already overlaps the proposed history use case. [News](https://www.filejuggler.com/news), [Actions](https://www.filejuggler.com/documentation/actions/)
- **Stack/license/price:** implementation language **UNVERIFIED**; commercial EULA, perpetual license covering future upgrades, 30-day trial. Exact current purchase amount **UNVERIFIED**: the official Buy page did not expose checkout pricing in the retrieved text. [License](https://www.filejuggler.com/documentation/buying-file-juggler/), [Trial](https://www.filejuggler.com/features/), [Buy](https://www.filejuggler.com/?buy=1)
- **Activity:** latest listed release **3.1.9, 2026-10-30**; source commit date **UNVERIFIED**. [Vendor news](https://www.filejuggler.com/news)

### Belvedere — Windows legacy organizer

- **Identity:** original repository is adampash/belvedere; mshorts/belvedere is explicitly a fork. The fork's README identifies AutoHotkey, NSIS installer, and GPLv3. Source is available; a current paid offering is **UNVERIFIED**. [Original](https://github.com/adampash/belvedere), [Fork README](https://github.com/mshorts/belvedere)
- **Behavior/triggers/rules:** inspected fork source stores GUI-created rules in `rules.ini`; conditions include name, extension, size, and dates. Repeated scan loop sleeps for a configured interval, default three minutes; this is polling, not proof of a filesystem-event watcher. [Source](https://github.com/mshorts/belvedere/blob/master/Belvedere.ahk)
- **Safety/index:** source exposes confirmation settings, optional `event.log`, overwrite options, Recycle Bin and permanent-delete actions. Persistent undo and catalog search are **UNVERIFIED**. [Source](https://github.com/mshorts/belvedere/blob/master/Belvedere.ahk)
- **Activity:** inspected fork source declares **0.7.1**; release publication date and latest original/fork commit dates **UNVERIFIED** because histories could not be retrieved. Do not substitute the fork's version for a verified original release. [Version constant](https://github.com/mshorts/belvedere/blob/master/Belvedere.ahk), [Original history endpoint](https://github.com/adampash/belvedere/commits/master/)

### fclones — duplicate-tool boundary

- **Behavior/triggers/rules:** manual CLI scans group identical files, then separate commands remove, move, link, or deduplicate storage. Selection uses CLI patterns, sizes, and priorities, not general organizer routing rules. Rust, MIT, freely available source; macOS Homebrew installation documented. [Repository](https://github.com/pkolaczk/fclones)
- **Safety/index:** inspectable reports, JSON/CSV output, `--dry-run`, optional persistent hash cache. This is not a general full-text catalog. Persistent undo **UNVERIFIED**; deletion/link replacement is outside this project's report-only duplicate invariant. [Usage and cache documentation](https://github.com/pkolaczk/fclones)
- **Activity:** latest listed release **v0.35.0**; matching top commit `a74f90d` is dated **2025-03-03**. Definitive live head **UNVERIFIED**. [Releases](https://github.com/pkolaczk/fclones/releases), [Commit history](https://github.com/pkolaczk/fclones/commits/main/)
- **Lesson, inference:** borrow the separation of finding from acting; do not spend the student budget trying to surpass this specialist's optimization breadth. [Documented algorithm/features](https://github.com/pkolaczk/fclones)

## AI organizers found in the 2024–2026 landscape

### LlamaFS — iyaja/llama-fs

- **Behavior/triggers/rules:** content-based renaming/organization, image/audio understanding; batch API and interactive watch daemon. API includes a natural-language `instruction`, rather than a documented deterministic rule DSL. Python backend, Electron frontend, MIT. [Repository and API example](https://github.com/iyaja/llama-fs)
- **Safety/index/price:** frontend reviews suggested structures; persistent undo, no-overwrite guarantee, and user-facing FTS catalog **UNVERIFIED**. README mentions an internal index/cache, which does not establish search. No product purchase price is advertised in the inspected README; hosted inference charges **UNVERIFIED**. [README](https://github.com/iyaja/llama-fs)
- **Local-mode caveat:** README advertises Ollama/incognito, but installation also says replacing Groq directly in code is TODO. A seamless fully local installation is **UNVERIFIED**. [Installation](https://github.com/iyaja/llama-fs#installation)
- **Activity:** top retrieved commit **2025-08-08**, `0a69371`; latest release and definitive current head **UNVERIFIED**. [History](https://github.com/iyaja/llama-fs/commits/main/)

### Local-File-Organizer — QiuYannnn

- **Behavior/triggers/rules:** manual Python CLI batch workflow, local Nexa SDK models, content/date/type modes for images and documents; MIT, no software purchase price advertised. No continuous watcher or declarative routing DSL verified. [Repository](https://github.com/QiuYannnn/Local-File-Organizer)
- **Safety:** dry run and text logging are documented. Crucially, the inspected executor uses **hardlinks or symlinks**, preserving source paths, rather than ordinary destructive relocation. Planned name collisions get counters. This is a different safety model from undoing moves; hardlinks are not independent backup copies. [Executor source](https://github.com/QiuYannnn/Local-File-Organizer/blob/main/data_processing_common.py)
- **Index/search:** persistent searchable catalog and explicit undo **UNVERIFIED**. “Easy retrieval” in the project description is not evidence of an implemented search command. [README](https://github.com/QiuYannnn/Local-File-Organizer)
- **Activity:** top retrieved commit **2024-10-01**, `a195599`; README labels **v0.0.2, 2024/09**, without an exact release day. Latest formal release/current live head **UNVERIFIED**. [History](https://github.com/QiuYannnn/Local-File-Organizer/commits/main/), [README](https://github.com/QiuYannnn/Local-File-Organizer)

### AI File Sorter — hyperfield

- **Behavior/triggers/rules:** manual desktop Analyze → editable review → Confirm & Sort; local/remote models, content analysis, category whitelists, and learning from approved corrections. [README](https://github.com/hyperfield/ai-file-sorter)
- **Safety:** dry-run From/To preview; persistent last-run undo, explicitly best-effort and skipping conflicts/changes. [Recovery workflow](https://github.com/hyperfield/ai-file-sorter#using-dry-run-and-undo)
- **Index/search:** SQLite categorization persistence supports resume; a general user-queryable FTS catalog is **UNVERIFIED**. [Maintainer explanation](https://github.com/hyperfield/ai-file-sorter/issues/120)
- **Stack/price:** C++20/Qt6/SQLite; macOS/Linux/Windows; free local core, optional donations, user-supplied remote credentials. [Requirements](https://github.com/hyperfield/ai-file-sorter) **License:** AGPL-3.0. [License file](https://github.com/hyperfield/ai-file-sorter/blob/main/LICENSE)
- **Activity/version boundary:** latest dated changelog entry **1.9.2, 2026-08-14**; maintainer discussed **upcoming**, not released, v2.0.0 on **2026-11-04**. Main-branch README capabilities are not automatically proof they ship in 1.9.2. Latest source commit **UNVERIFIED**. [Changelog](https://github.com/hyperfield/ai-file-sorter/blob/main/CHANGELOG.md), [Issue #115](https://github.com/hyperfield/ai-file-sorter/issues/115)

### Desktop Janitor — electleaf

- **Behavior/triggers/rules:** Python/watchdog watcher plus initial scan; local Ollama classification; taxonomy in `config.py`, settings in `.env`, low confidence routes to `_Unsorted`. [Repository](https://github.com/electleaf/Desktop-Janitor)
- **Safety/index:** documents temporary-file filters, stable-size waiting, numeric suffixes instead of overwriting, dry run, SQLite move/fingerprint ledger, and undo of latest batch. General catalog search and crash correctness **UNVERIFIED**. [Workflow](https://github.com/electleaf/Desktop-Janitor#how-it-works)
- **License/price/activity:** README describes free/offline operation. License grant, dated release, latest commit date, and first-publication year **UNVERIFIED**; source visibility alone does not establish an open-source license. Treat as an observed functional counterexample, not proof of mature deployment. [Repository](https://github.com/electleaf/Desktop-Janitor)

### fileops-hub — isiraglobal/File-Organiser

- **Behavior/triggers/rules:** Python CLI with batch, watch, and natural-language chat; local or hosted model providers. [Repository](https://github.com/isiraglobal/File-Organiser)
- **Safety/index:** documents sandbox boundaries, preview/confirmation, append-only JSONL audit log, undo, and SHA-256 duplicate handling including soft deletion. General FTS catalog **UNVERIFIED**; soft deletion does not meet this project's never-delete invariant. [README](https://github.com/isiraglobal/File-Organiser)
- **License/price/activity:** exact license, software price, first-publication date, latest release and latest commit date **UNVERIFIED** in the inspected material. Provider costs are separate. Include to falsify a broad “no AI CLI has watch/audit/undo” claim, not as a production-readiness endorsement. [Repository](https://github.com/isiraglobal/File-Organiser)

### TidyMind — commercial macOS AI organizer

- **Behavior/triggers/rules:** user selects a folder and approves an editable plan; local MLX content/OCR organization, metadata sorting, renaming, and duplicate finding. Website now lists saved/reapplied Schemes; no background watcher or text rule DSL verified. [Developer site](https://www.mkarim.us/tidymind/)
- **Safety/index:** developer promises session undo and preview; duplicate removal trashes selected copies. Durable undo across restarts, changed-file conflict handling, and general indexed search **UNVERIFIED**. [Website](https://www.mkarim.us/tidymind/), [Users asking about recovery](https://www.reddit.com/r/macapps/comments/1wj0sx2/tidymind_ondevice_ai_file_organizer_for_mac_plans/)
- **Stack/license/price:** implementation language **UNVERIFIED** (MLX is a framework, not proof of language); commercial App Store app using Apple's standard EULA. US storefront: free analysis/preview, Pro **$14.99/year or $29.99 lifetime**; requires macOS 15 and Apple M1+. [App Store](https://apps.apple.com/us/app/tidymind-ai-file-organizer/id6805674626?mt=12)
- **Activity:** available in the inspected 2026 storefront and developer launch thread; exact latest version, release date, and private commit date **UNVERIFIED**. Do not derive a release date from Reddit's relative-age label. [Store](https://apps.apple.com/us/app/tidymind-ai-file-organizer/id6805674626?mt=12), [Developer thread](https://www.reddit.com/r/macapps/comments/1wj0sx2/tidymind_ondevice_ai_file_organizer_for_mac_plans/)

## Demand, counterexamples, and feasible differentiation

### What people actually ask for

| Primary evidence | Verified observation | Implication (inference) |
|---|---|---|
| [AI File Sorter #102](https://github.com/hyperfield/ai-file-sorter/issues/102), 2026-06-11 | User requests editable rules, extension routing, prescribed folders and naming. | A deterministic rule file remains useful even where AI categorization exists. |
| [AI File Sorter #115](https://github.com/hyperfield/ai-file-sorter/issues/115), 2026-08-25; maintainer 2026-11-04 | User reports poor collection taxonomy; another agrees. Maintainer says upcoming 2.0 supports existing structures/descriptions, but not `sort.md` or collection-semantic filename templates. | Respect the user's destinations; do not pitch existing-folder support as an uncontested gap. |
| [organize #18](https://github.com/tfeldmann/organize/issues/18) | Users ask for native watching rather than scheduled/external invocation; maintainer describes external watchers. | An integrated watch command improves this particular CLI workflow; it is not an industry first. |
| [Downloads Organiser thread](https://www.reddit.com/r/macapps/comments/1ve8xzv/downloads_organiser_organise_my_mess/) | Comment requests partial-download handling and rule/old-path/new-path log plus undo; developer says partial filtering is already handled. | Demand is evidence for trustworthy automation, not proof competitors ignore downloads. |
| [TidyMind thread](https://www.reddit.com/r/macapps/comments/1wj0sx2/tidymind_ondevice_ai_file_organizer_for_mac_plans/) | Users request dry-run, undo, exclusion lists, and reusable structures. Developer explains preview/undo; website now advertises reusable Schemes. | Clear recovery and exclusions matter; old feature requests must be checked against newer product docs. |

### Adjacent products that limit novelty claims

- **Attic:** developer's 2026-10-15 launch describes native Swift/SwiftUI/AppKit, scheduled/manual sweeps, moves without automatic deletion, incomplete-download skipping and one-click undo. This directly counters “never-delete + undo is new.” Full license/price/latest-version audit **UNVERIFIED** here. [Developer launch](https://www.reddit.com/r/macapps/comments/1x6pywz/attic_10_a_menu_bar_app_that_puts_old_screenshots/)
- **AutoShelf:** developer documents folder watching, GUI rules, templates, CLI/MCP and last-batch undo. Therefore “a Mac organizer with a CLI” is also insufficient positioning. Full language/license/current-price/release audit **UNVERIFIED** here. [Developer announcement](https://www.reddit.com/r/macapps/comments/1uryfqz/autoshelf_20_watch_your_folders_and_autoorganize/), [Earlier feature announcement](https://www.reddit.com/r/macapps/comments/1tgo2sq/autoshelf_lifetime_watch_your_folders_and/)
- **Dropit for Mac is not Windows DropIt:** its developer documents a local name/path/size/date index, duplicate finding, and cleanup via Trash/Put Back. It is adjacent disk cleanup/search, not evidence about the Windows organizer's implementation. Search plus cleanup is already occupied territory. [Mac product help](https://dropit.host/help)

### Recommended 25-hour boundary — design proposal, not a verified estimate

Keep the fixed C++20/OOP/CMake direction. Suggested positioning: **“An inspectable Downloads organizer: your rules, recorded moves, searchable paths, and undo that refuses conflicts.”** This is an engineering focus, not a claim of invention; rules and reversible moves already exist. [organize](https://github.com/tfeldmann/organize), [Hazel](https://www.noodlesoft.com/manual/hazel/work-with-folders-rules/manage-rules/revert-a-file/)

Proposed effort cap, including teaching time; feasibility remains **UNVERIFIED** until implementation:

| Work | Hours | Reviewable result |
|---|---:|---|
| Narrow rules + `run --dry-run` | 4 | First matching rule, matched predicate, old/new path, skip reason. |
| Safe mover + SQLite journal + `undo` | 8 | Refuse overwrites in both directions; record intent/completion; detect interrupted/partial runs. |
| Catalog + FTS5 `search` + report-only `dupes` | 5 | Search names/paths and rule/history fields; current path and original path tied to the same record. |
| FSEvents watch + download guard | 4 | Initial/catch-up scan, idempotent event processing, temporary-file filtering and stability delay. |
| Failure demonstrations, docs and teaching buffer | 4 | Occupied undo destination, changed file, repeated event, partial download, interruption between move and DB completion. |

These are proposed acceptance targets. Start with one Downloads root and same-volume moves; skip unsupported cross-volume moves explicitly. Treat filename/path FTS as the initial scope: **FTS5 does not itself extract PDF/Office contents**, so do not promise content search without implementing extraction. The SQLite/filesystem boundary requires an explicit reconciliation design rather than assuming a SQL transaction reverses a filesystem move. [SQLite FTS5](https://www.sqlite.org/fts5.html), [SQLite transaction scope](https://www.sqlite.org/lang_transaction.html), [Apple rename semantics](https://developer.apple.com/library/archive/documentation/System/Conceptual/ManPages_iPhoneOS/man2/rename.2.html)

## Comparison table

**U = UNVERIFIED.** Search column distinguishes retrieval from caches/logs. Activity is the last *observed* release/commit, with the qualifications above; all rows link to primary evidence. Prices/licenses/activity are fully qualified in the profiles.

| Tool | Trigger / rule format | Undo and safety | Index/search | Language; license; price | Observed activity |
|---|---|---|---|---|---|
| [Hazel](https://www.noodlesoft.com/manual/hazel/hazel-basics/about-folders-rules/) | Watch/time/manual; GUI | [Preview; selected-action revert](https://www.noodlesoft.com/manual/hazel/work-with-folders-rules/manage-rules/revert-a-file/) | Logs/status; catalog U | [Language U; commercial; $42 single](https://www.noodlesoft.com/kb/hazel-6-faq/) | [6.1.2, 2026-02-18](https://www.noodlesoft.com/release_notes) |
| [organize](https://github.com/tfeldmann/organize) | Manual/external scheduler or watcher; YAML/JSON | [Simulation; selectable conflicts/deletion; undo U](https://tfeldmann.github.io/organize/actions/) | Dupes; catalog U | Python; MIT; free | [3.3.0, 2024-11-25; commit 2026-03-15](https://github.com/tfeldmann/organize/commits/main/) |
| [Maid](https://raw.githubusercontent.com/maid/maid/master/README.md) | Watch/repeat/manual/cron; Ruby DSL | Dry-run, no overwrite, log; undo U | Catalog U | Ruby; GPLv2; free source | [0.12.0, 2026-10-17](https://github.com/maid/maid/releases) |
| [DropIt](https://www.dropitproject.com/) | Manual/drop/interval; GUI associations | Log; destructive actions; undo U | Lists; catalog U | AutoIt; GPL; free | 8.5.1, literal `10/02/2018` |
| [File Juggler](https://www.filejuggler.com/documentation/introduction-to-file-juggler/) | Watch/fallback scans; GUI | [Preview/log; undo U](https://www.filejuggler.com/news) | Searchable log; catalog U | [Language U; commercial; amount U](https://www.filejuggler.com/documentation/buying-file-juggler/) | [3.1.9, 2026-10-30](https://www.filejuggler.com/news) |
| [Belvedere](https://github.com/mshorts/belvedere/blob/master/Belvedere.ahk) | Polling; GUI/INI | Confirmation/log optional; undo U | Catalog U | [AutoHotkey; GPLv3; paid offering U](https://github.com/mshorts/belvedere) | Fork constant 0.7.1; dates U |
| [fclones](https://github.com/pkolaczk/fclones) | Manual; CLI flags | Report/dry-run; undo U | Hash cache/reports, not FTS | Rust; MIT; free | [0.35.0/top commit 2025-03-03](https://github.com/pkolaczk/fclones/commits/main/) |
| [LlamaFS](https://github.com/iyaja/llama-fs) | Batch/watch; natural language | Review; durable undo U | Internal cache; query UI U | Python/Electron; MIT; API costs U | [Top commit 2025-08-08](https://github.com/iyaja/llama-fs/commits/main/) |
| [Local-File-Organizer](https://github.com/QiuYannnn/Local-File-Organizer) | Manual; content/date/type modes | [Dry-run; links retain originals; undo U](https://github.com/QiuYannnn/Local-File-Organizer/blob/main/data_processing_common.py) | Catalog U | Python; MIT; no advertised purchase | [Top commit 2024-10-01](https://github.com/QiuYannnn/Local-File-Organizer/commits/main/) |
| [AI File Sorter](https://github.com/hyperfield/ai-file-sorter) | Manual review; AI/whitelists | Persistent last-run undo; conflict skipping | SQLite categorization; FTS U | C++20/Qt6; AGPL3; free local core | [1.9.2, 2026-08-14](https://github.com/hyperfield/ai-file-sorter/blob/main/CHANGELOG.md) |
| [Desktop Janitor](https://github.com/electleaf/Desktop-Janitor) | Watch/initial scan; Python taxonomy/.env | Stability check, suffixes, dry-run/undo | SQLite ledger; search U | Python; license U; says free | Latest release/commit U |
| [fileops-hub](https://github.com/isiraglobal/File-Organiser) | Chat/batch/watch; natural language | Preview, JSONL log, undo; soft-delete option | Audit log; FTS U | Python; license/price U | Latest release/commit U |
| [TidyMind](https://www.mkarim.us/tidymind/) | Manual; AI plan/Schemes | Review/session undo; durability U | Dupes; catalog U | [Language U; commercial; $14.99/yr or $29.99](https://apps.apple.com/us/app/tidymind-ai-file-organizer/id6805674626?mt=12) | Latest version/date U |

## “Gaps nobody fills” — bounded findings, not universal claims

**A literal claim that nobody fills these gaps is UNVERIFIED.** The following combinations were not established in the inspected evidence; they are candidate differentiators to validate, not proven empty markets.

1. **One query joining retrieval and provenance:** `search invoice` returns current path, original download path, rule/reason and run ID, with undo against that record. File Juggler already has searchable logs, AI File Sorter has categorization persistence, and fclones has hash caching; none of those sources establishes this exact CLI workflow. Build the join and demonstrate it. [File Juggler log](https://www.filejuggler.com/news), [AI File Sorter persistence](https://github.com/hyperfield/ai-file-sorter/issues/120), [fclones cache](https://github.com/pkolaczk/fclones)
2. **A small declarative, model-free CLI with a mandatory reversible-move policy:** organize supplies rich rules but permits destructive actions; Hazel supplies revert but excludes several effects. AI File Sorter supplies safe review/undo but users still request explicit routing. The gap is the deliberately restricted combination, not the existence of rules or undo. [organize actions](https://tfeldmann.github.io/organize/actions/), [Hazel scope](https://www.noodlesoft.com/manual/hazel/work-with-folders-rules/manage-rules/revert-a-file/), [Routing demand](https://github.com/hyperfield/ai-file-sorter/issues/102)
3. **Recovery whose failure behavior is demonstrated and queryable:** document and show occupied destinations, edited files, interrupted runs, and repeat undo without clobbering data. AI File Sorter already skips conflicts/changes, so matching that is baseline; the portfolio distinction would be a readable implementation and reproducible failure demonstrations. Crash-consistency superiority over competitors is **UNVERIFIED**. [Existing undo behavior](https://github.com/hyperfield/ai-file-sorter#using-dry-run-and-undo), [User recovery questions](https://www.reddit.com/r/macapps/comments/1wj0sx2/tidymind_ondevice_ai_file_organizer_for_mac_plans/)
4. **Explain why an arrival was left alone:** expose pending-download, no-match, excluded, conflict, and already-processed states in the same CLI history. Desktop Janitor already documents filtering/stability/idempotency, and Hazel previews per-condition matches; the opportunity is making these states a coherent inspectable record. Completeness across every browser/downloader is **UNVERIFIED** and should not be promised. [Desktop Janitor workflow](https://github.com/electleaf/Desktop-Janitor#how-it-works), [Hazel preview](https://www.noodlesoft.com/manual/hazel/work-with-folders-rules/create-edit-rules/preview-a-rule/), [Actual download-safety requests](https://www.reddit.com/r/macapps/comments/1ve8xzv/downloads_organiser_organise_my_mess/)

These are **product and engineering hypotheses**. The defensible claim after implementation is the exact supported workflow and tested safety behavior, not “the first safe file organizer.” [Hazel recovery prior art](https://www.noodlesoft.com/manual/hazel/work-with-folders-rules/manage-rules/revert-a-file/), [Attic's move-only/undo precedent](https://www.reddit.com/r/macapps/comments/1x6pywz/attic_10_a_menu_bar_app_that_puts_old_screenshots/)
