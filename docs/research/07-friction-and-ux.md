# Why people don't use file organizers, why they quit, who cares, and what UX they want

Date: 2026-11-14. Four Haiku agents, read-only, on user reports and vendor/primary pages. **Evidence is weak to
moderate:** Reddit could not be reached by any agent, most abandonment evidence dates from 2020-2021, and several Apple
pages could not be fetched. Facts are "reported by the agent"; I did not re-open the URLs. UNVERIFIED means the agent
could not confirm it. *(judgement)* marks my own reading. Builds on `01`-`06`; does not repeat them.

## 1. Friction, ranked by evidence

1. **Silent failure.** Rules stop firing and nothing says why. "some of my rules no longer run automatically"
   (Hazel, 2021) https://talk.automators.fm/t/hazel-no-longer-running-certain-rules-automatically/11972 ; "Sometimes it
   doesn't fire on certain folders" (Mar 2026) https://talk.macpowerusers.com/t/is-hazel-dying/44699
2. **Permissions break quietly.** The helper loses Full Disk Access and the app looks fine (2021 thread above);
   "the vast majority of Hazel users have no idea how the different executables work together" (Noodlesoft, Oct 2022)
   https://www.noodlesoft.com/blog/2022/10/20/the-bundle-blame-game/
3. **Rules go stale.** "a significant number of the 26 file renaming rules fails" each month, and fixing them "is longer
   than the time it takes me to manually rename" (Mar 2026, MacPowerUsers thread above).
4. **Debugging is trial and error.** https://www.macworld.com/article/216958/hazel-the-standout-file-organizer-gets-even-smarter.html ;
   live preview helped https://www.macstories.net/mac/hazel-4-adds-rule-previewing-sync-and-more/
5. **Setup cost on built-ins.** Folder Actions "somewhat hidden", Shortcuts has quirks and no "kind" filter (Six Colors,
   Feb 2026) https://sixcolors.com/post/2026/02/making-the-most-of-shortcuts-automations-in-macos-tahoe-podcasting-file-management/
6. **Watchers miss files added in bulk.** Apple Community, 2020: "Folder Actions can miss files when many are added at
   once" https://discussions.apple.com/thread/251450968
7. **Lower confidence (vendor claims or no direct quote):** fear of wrong-folder moves
   (https://www.promptquorum.com/power-local-llm/ai-file-sorter-review ; https://rename-landing.pages.dev/blog/ai-file-organizer),
   not knowing where a file went, and File Juggler's own warning that it moves and deletes "without warning"
   https://www.filejuggler.com/documentation/introduction-to-file-juggler/
8. Price and trial details are UNVERIFIED for most tools (Sortio free tier of 5 AI sorts a month is from a search snippet
   only: https://apps.apple.com/app/id6737292062 ).

## 2. Why most people don't use organizers, and why people quit

- **No survey** measuring why most people skip organizers was found. "They use search" and "good enough" are UNVERIFIED
  as stated.
- **Folders feel natural, search is a last resort** (Bergman and Whittaker 2016, via a review, not read directly):
  https://timharford.com/2017/01/embrace-the-digital-pile-up/ . But a 2011 email study found search "works at least as
  well as navigating through a folder structure" (same source; email, not general files). No study showing filers
  re-find faster than pilers was found. Teevan et al. 2004 on "orienteering":
  https://www.microsoft.com/en-us/research/publication/perfect-search-engine-not-enough-study-orienteering-behavior-directed-search/
- **Abandonment:** the clearest account is one 2020 post: Hazel "unreliable at executing those rules", a rule per
  subfolder "would be more work than just tagging the files by hand", running it "a waste of resources", "my three-year
  experiment with it is over" https://leancrew.com/all-this/2020/02/my-trouble-with-hazel/ . A 2020 forum thread reports
  rules not running because the helper stopped https://www.noodlesoft.com/forums/viewtopic.php?t=13335 . No 2023-2026
  abandonment threads were found. Subscription fatigue and "forgot it was running" are UNVERIFIED.
- *(judgement)* A new tool cannot beat the search-is-good-enough habit. It can only serve people who already keep
  folders and resent the upkeep. It can realistically change silent failure, maintenance, and trust, which are the
  reasons actually documented.

## 3. Who cares enough (niches)

Ranked by evidence of sustained care; subreddit sizes are UNVERIFIED because Reddit was blocked.

1. **Students and researchers (Zotero users).** The Zotero attachment-renaming plugin has 1,403 stars, created 2023,
   last pushed 2026-11-04 https://github.com/MuiseDestiny/zotero-attanger ; users ask how to rename PDFs
   https://forums.zotero.org/discussion/101862/how-to-change-names-of-the-attached-pdfs-of-an-entry ; Zotero 7 now renames
   files itself https://www.zotero.org/support/file_renaming . They install a Zotero plugin, not a Homebrew CLI.
2. **Developers with messy Downloads.** Real pain, mostly DIY: Hacker News "organize my Downloads" posts get 0-6 points
   (https://news.ycombinator.com/item?id=43973774 , https://news.ycombinator.com/item?id=46435809 ); the most-starred
   Downloads organizer found is a tray GUI, hsr88/mouzi, 1,062 stars https://github.com/hsr88/mouzi . CLI users exist:
   `fd` had 51,659 Homebrew install events in 30 days (events, not unique users) https://formulae.brew.sh/analytics/install/30d/
3. **Receipts and tax documents:** deadline-driven, dominated by scanning SaaS (https://www.shoeboxed.com/blog/how-to-organize-receipts-electronically/),
   hard to reach from GitHub.
4. **Data hoarders:** plausible, no primary evidence found. UNVERIFIED.
5. **Freelancers:** the buying trigger is accounting software, not file organisation.
6. **Photographers and videographers:** Lightroom already imports into date folders
   https://lightroomkillertips.com/?p=15495 ; vendors warn against moving files outside it
   https://imagen-ai.com/post/lightroom-workflow-file-management/
7. **Screenshot and recording users:** no evidence found. UNVERIFIED.
- Commercial signal: Tidy Downloads ($4.99) shows too few ratings to display https://apps.apple.com/app/id6753870080 ,
  which suggests a small paid market for a generic Downloads organiser.
- *(judgement)* No niche is proven. Best guess for a first audience: students and developers with PDF- and
  installer-heavy Downloads. Cheap validation beats more desk research.

## 4. UX: what builds trust

- **Preview before acting and undo that survives restarts** are explicitly requested: a Tidy user asked for "a quick undo
  or staging area where I can preview what Tidy is about to do" https://www.producthunt.com/posts/tidy-6 (snippet-level);
  Hoolo commenters liked seeing planned moves first https://www.producthunt.com/products/hoolo?embed=true
- **The visible gap is tools that act in the background with no preview or approval** (e.g. Smart AI Renamer,
  https://apps.apple.com/app/id6757485996 ); users want a safeguard such as a scheduled dry run with a diff
  (Hoolo link above).
- Hazel previews which rules match a file https://www.macworld.com/article/216958/hazel-the-standout-file-organizer-gets-even-smarter.html .
  The agent found no Hazel undo, but `01-prior-art.md` documents Hazel 6 Revert from Noodlesoft's manual, so that
  finding is wrong; trust 01.
- Apple's menu-bar, notification and undo guidelines could not be fetched: UNVERIFIED. Check
  https://developer.apple.com/design/human-interface-guidelines/menu-bar-extras and
  https://developer.apple.com/design/human-interface-guidelines/undo-and-redo directly.
- Interface preference (CLI vs menu bar vs Finder vs Raycast/Alfred) was not researched. UNVERIFIED.

## 5. Shipping constraints for a GUI (all UNVERIFIED)

- Outside the App Store an app needs Developer ID signing and notarization (about $99 a year, from general knowledge;
  the Apple pages could not be fetched) https://developer.apple.com/documentation/security/notarizing-macos-software-before-distribution
- Homebrew 5 reportedly audits casks for notarization, with failing casks slated for removal by September 2026
  (secondhand) https://workbrew.com/blog/what-homebrew-5-0-0-means-for-your-mac-fleet ; current enforcement not
  confirmed; acceptable-casks rules: https://docs.brew.sh/Acceptable-Casks
- *(judgement)* A Homebrew formula built from source avoids the notarization question, and a terminal UI avoids adding
  Swift as a second language.

## 6. What this means for Tidemark *(judgement)*

- The ADR 0004 headline ("leave it running, undo anything, even after a crash") is not what the sources complain
  about. Their documented pain is silent failure, setup and maintenance cost, and not trusting a background tool.
- Rules are the wrong centre: writing and maintaining them is the cost people quit over.
- Candidate ideas, ranked for one builder in 1-2 months: (1) a propose-and-approve inbox with a terminal review screen
  and notifications; (2) "graduation", where a proposal approved three times becomes an automatic rule; (3) health and
  visibility, so the tool says when it has stopped or lost permissions; (4) download origin as a predicate (Hazel overlap
  UNVERIFIED); (5) keep intent-record moves, undo and recovery as quiet engineering.
- Not recommended now: a menu-bar app, learning from manual Finder moves, AI sorting.
- Open decisions are in the review plan, not here.
