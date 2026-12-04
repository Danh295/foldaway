# How to ship a small macOS-only C++/CMake CLI through Homebrew (late 2026)

Date: 2026-12-03. One agent, read-only. **Evidence is strong for Homebrew mechanics** (read from the Homebrew 7.0.19
install on this Mac: `/opt/homebrew/docs/*.md` and `/opt/homebrew/Library/Homebrew/*.rb`; nothing was installed, tapped
or changed) **and for what other projects do** (their repos, read with `gh api`). **It is weak for macOS privacy
permissions (TCC):** no Apple primary source was reached; the only evidence is third-party bug reports, and I did not test on a Mac. CONFIRMED = seen in the
source or repo cited. GUESS = my reading or unverified. Docs under `/opt/homebrew/docs/` are the same files that
publish at `https://docs.brew.sh/<Page-Name>`; I cite the local path. Not reachable or not checked: Apple's own TCC
documentation; GoReleaser's `prebuilt` builder page (404) so I cannot say whether it is Pro-only; Reddit and
Hacker News; Homebrew's 6.0.0 blog post (cited by the docs, not opened).
Builds on `docs/research/` `01`-`09`; the formula, workflow and release notes it judges are
`packaging/homebrew/foldaway.rb`, `.github/workflows/homebrew.yml`, `packaging/homebrew/RELEASING.md`.

## 1. What foldaway has today

- CONFIRMED: `Danh295/foldaway` is public, 0 stars, 0 forks, 0 watchers, created 2026-11-08 (GitHub API, 2026-12-03). No
  release tag yet.
- CONFIRMED: the formula builds from a tag tarball with three pinned `resource` blocks, has `service do` (30 min,
  label `sh.brew.foldaway`) and a `test do`. The `homebrew` CI job builds, tests and audits it in a throwaway tap.
  The last green run (id 47257479038, 2026-12-04, macos-15) spent **25 seconds** on `brew install --build-from-source`
  and 8 on `brew test` (`gh run view`, step timestamps).
- CONFIRMED: RELEASING.md plans option 1 (a separate `homebrew-foldaway` repo, formula copied in by hand each release).

## 2. The facts all six options share

1. **Taps need trust (new since Homebrew 6.0.0).** "Non-official taps require explicit trust by default."
   `brew install user/repo/formula` "trusts only that item"; tapping alone does not, and installing by short name
   needs `brew trust` first. `/opt/homebrew/docs/Tap-Trust.md`, `/opt/homebrew/docs/Taps.md`. CONFIRMED. So the
   fully qualified install command is the one to put in the README. Real projects now print `brew trust` lines:
   https://github.com/khoi/sand#readme, https://github.com/utkudarilmaz/monctl#readme.
2. **`brew services` is formulae only.** `Library/Homebrew/services/` is built on `FormulaWrapper` (a wrapper around a
   `Formula`; no cask code path), and the Cask Cookbook has no `service do` (its `service` stanza means a macOS
   Services bundle in `~/Library/Services`, `Cask-Cookbook.md` line 182). CONFIRMED for formulae, and by absence for casks.
3. **Every install is a new binary.** A source build, a bottle and a cask each put a new executable on disk per version.
   Homebrew also re-signs relocated bottle binaries ad hoc (`Library/Homebrew/extend/os/mac/keg.rb`,
   `codesign --sign - --force`). CONFIRMED. This matters for section 8.

## 3. Option 1: a separate `homebrew-<name>` tap

- **Install:** `brew install danh295/foldaway/foldaway` (one line, taps and trusts in one go).
  `/opt/homebrew/docs/How-to-Create-and-Maintain-a-Tap.md` ("Direct installation (recommended)"). CONFIRMED.
- **Layout:** `Formula/`, `HomebrewFormula/` or repo root, first one that exists wins. Same doc, and `tap.rb`
  `potential_formula_dirs = [path/"Formula", path/"HomebrewFormula", path]`, `formula_dir` takes the first that is a
  directory (`/opt/homebrew/Library/Homebrew/tap.rb` lines 1035-1046). CONFIRMED.
- **Release work per version (current RELEASING.md):** bump version, tag, hash the tarball, edit the formula in the
  main repo, copy it to the tap, push both. About 6 steps, two repos, one hand-copy that can drift.
- **Can be automated:** `brew tap-new` now writes three workflows: `tests.yml` (`brew test-bot` on PRs and pushes),
  `publish.yml` (`brew pr-pull`, run by hand with a PR number) and `autobump.yml` (daily `brew bump --no-fork
  --open-pr --bump-synced --tap=...`, which opens a PR when upstream has a newer version). The tap-new options are
  `--no-git`, `--branch`, `--github-packages`; `--pull-label` is "Ignored; publishing pull requests is now manually
  dispatched" (`/opt/homebrew/Library/Homebrew/dev-cmd/tap-new.rb`; templates in `/opt/homebrew/.github/workflows/tap-new-*.yml`).
  CONFIRMED. The 2020 blog post that tells you to add a `pr-pull` label
  (https://brew.sh/2020/11/18/homebrew-tap-with-bottles-uploaded-to-github-releases/) is out of date on that point.
- **`brew upgrade`:** works after `brew update` pulls the tap; users get new versions without doing anything else. CONFIRMED (Taps.md: "Homebrew updates the repository during `brew update`").
- **`brew services`:** yes. **TCC:** no effect beyond section 8.
- **Cost:** a second repo and its token or workflow permissions. **Benefit:** the tap is tiny (a clone is a few files),
  the install line is standard, and the formula in the tap is the only source of truth Homebrew reads.

## 4. Option 2: the formula inside the main repo, tapped by URL

- **Homebrew source confirms the lookup order** `Formula/`, then `HomebrewFormula/`, then the repo root
  (`tap.rb` line 1046, above; same text in `How-to-Create-and-Maintain-a-Tap.md`). CONFIRMED.
- **Install is two commands**, because the one-argument form only maps to `github.com/<user>/homebrew-<repo>`
  (`Taps.md`: "`brew tap <user>/<repository>` clones `https://github.com/<user>/homebrew-<repository>`"; the two-argument
  form "clones a repository from the specified Git URL"). So:
  ```
  brew tap Danh295/foldaway https://github.com/Danh295/foldaway
  brew install danh295/foldaway/foldaway
  ```
  CONFIRMED from the docs; I did not run it. GUESS: `brew install user/repo/formula` alone will not find a tap
  whose repo is not named `homebrew-*`, since it only auto-taps the default remote.
- **Used in the wild, by sizeable projects:** jundot/omlx (24k stars) tells users `brew tap jundot/omlx
  https://github.com/jundot/omlx` then `brew install jundot/omlx/omlx`, with `Formula/omlx.rb` in the main repo
  (https://github.com/jundot/omlx); also khoi/sand, utkudarilmaz/monctl, tuchg/Lucarne (section 11). CONFIRMED.
- **Release work per version:** one repo. No chicken-and-egg problem as long as the formula points at the tag tarball and
  is updated on `main` after the tag. omlx does exactly this: a workflow on `release: published` downloads the tag
  tarball, hashes it, `sed`s only the two-space-indent `url` and `sha256` (not the resources'), and pushes to `main`
  (https://github.com/jundot/omlx/blob/main/.github/workflows/update-formula.yml). CONFIRMED. foldaway's CI already
  uses the same two-space-indent trick.
- **`brew upgrade`:** works (tap updates on `brew update`). **`brew services`:** yes.
- **Costs:** the tap clone is the whole project history; every push to `main` that touches the formula is what users
  get (no tagged-only tap, so a broken `main` formula breaks installs: GUESS, but follows from "tap tracks the default
  branch"); two-line install; also `brew update` on every user's Mac pulls your repo. **No `brew tap-new` autobump or
  test-bot** unless you add the workflows by hand.

## 5. Option 3: submit to homebrew-core

Source: `/opt/homebrew/docs/Package-Acceptance-Policy.md` and `Acceptable-Formulae.md` (both last reviewed 2026-07-18);
the numbers also live in `Library/Homebrew/utils/shared_audits.rb` (`GITHUB_NOTABILITY_THRESHOLDS`, `age_days >= 30`) and
`formula_auditor.rb` `check_repository_notability`. All CONFIRMED.

- **Notability:** "at least 30 forks, 30 watchers or 75 stars." For a self-submission (repository owner, or a commit
  author whose email is at the package's homepage/url/head domain): "at least 90 forks, 90 watchers or 225 stars."
  A self-submission is not banned any more, it just needs the higher bar. (Your brief said "no self-submitted"; the
  2026 policy no longer says that.) "A code repository less than 30 days old is normally not eligible."
  Maintainers can still make exceptions ("Maintainer discretion").
- **Stable release:** "Upstream must identify the packaged version as stable and provide an immutable tag or release";
  software without one "is not eligible." Sources must be checksummed archives or tags; no moving branches.
- **Also:** a working `livecheck` for new packages; actively maintained; builds with current Apple clang; must build
  and pass tests on the core CI matrix (macOS and Linux) but "an explicit platform restriction may be eligible when
  upstream does not support a platform and the remaining support is useful" (so `depends_on :macos` is allowed in
  principle); downstream-only patches not allowed; vendored dependencies are discouraged when a Homebrew formula exists
  (CLI11, toml++ and SQLite all have core formulae, so a core reviewer may ask foldaway to use them: GUESS, from "Vendored dependencies").
- **Could foldaway qualify?** Not now: 0 stars, no tag, repo is 25 days old (turns 30 on 2026-12-08). Later: tagged
  v0.1+, and either 225 stars / 90 forks / 90 watchers if Danny submits it, or 75 / 30 / 30 if someone else does. A
  tool this niche (Mac Downloads tidier) reaching 225 stars is GUESS-unlikely within the 1-2 month budget.
- **If accepted:** `brew install foldaway` with bottles built by BrewTestBot, `brew upgrade` as normal, and bumps by
  Homebrew's own autobump (`tap.autobump`, `bump.rb` line 196). The cost is control: PR review for each change, and the
  `service do` block has to pass `brew audit --strict --new`.

## 6. Option 4: bottles (prebuilt binaries) in a third-party tap

- **How:** `brew tap-new` workflows build bottles on each PR with `brew test-bot`, upload them as artifacts; after review
  you run `brew pr-pull --tap=... --head-sha=...` (or the generated `brew pr-pull` workflow) which publishes bottles to
  GitHub Releases, or to GitHub Packages with `brew tap-new --github-packages`, and commits the `bottle do` block
  (`How-to-Create-and-Maintain-a-Tap.md`; `tap-new-publish.yml`). CONFIRMED. The Homebrew bottles doc says a bottle is
  used automatically when the formula has a matching one, and not with `--build-from-source` or options (`Bottles.md`).
- **Extra work per version:** open a PR for the formula bump, wait for test-bot on `macos-26` plus an ubuntu container (the
  template matrix, `tap-new-tests.yml`), then run `pr-pull`. Two review steps instead of a direct push.
  Bottles are built for specific macOS names (`arm64_tahoe`, `sequoia`...), so a user on an older macOS than you
  built for falls back to a source build (GUESS from the `bottle do` DSL in `Bottles.md`).
- **What it changes for install time:** very little for foldaway. Measured: **~25 s** to build from source on a
  macos-15 runner (section 1). A bottle would cut that to a few seconds of download. GUESS: a user's laptop is slower than a
  runner but still well under a minute; CMake is a build-only dependency and brew installs it (a bottled download) if missing, so a
  first install may add the time to fetch CMake. Users also need Xcode Command Line Tools to build, which
  Homebrew requires anyway (GUESS: any developer user has them).
- **Verdict:** real projects of this size skip bottles: omlx, monctl and Lucarne have no `bottle do` block
  (CONFIRMED by `grep -c 'bottle do'` = 0 on each formula). khoi/sand does bottle, with its own hand-written
  `brew bottle --root-url` workflow (https://github.com/khoi/sand/blob/main/.github/workflows/publish-tap.yml).
  Not worth it at 25 s.

## 7. Option 5: release automation

| Tool | What it does | Fits foldaway? |
|---|---|---|
| `brew bump-formula-pr` | Opens a PR that changes `url` and `sha256` (or tag and revision) of one formula. It cannot switch a formula between URL style and tag style, and only touches the main `url`, so `resource` blocks stay as you wrote them (`Manpage.md` line 3157). | Yes, for a tap in a separate repo. For core it is the standard way. |
| `brew bump` / tap-new `autobump.yml` | Daily cron in the tap, opens a PR for new upstream versions found by livecheck. CONFIRMED in `tap-new-autobump.yml`. | Yes for option 1; nothing to write. |
| dawidd6/action-homebrew-bump-formula | A GitHub Action wrapping `brew bump-formula-pr`; needs a PAT (`public_repo`, `workflow`), formula URL must contain the version. https://github.com/dawidd6/action-homebrew-bump-formula . 121 stars; no release info visible to me. | Works, but `tap-new`'s own `autobump.yml` now does the same without a third-party action. |
| Hand-written workflow (omlx style) | On release, `sed` the formula and push. https://github.com/jundot/omlx/blob/main/.github/workflows/update-formula.yml | Best fit for option 2, about 20 lines. |
| GoReleaser | **Homebrew formulas are deprecated:** "Deprecated in v2.10. Homebrew Casks should be used instead." https://goreleaser.com/customization/homebrew_formulas/ . The cask page (since v2.10): casks are built from release archives, "Casks are supposed to be signed", and unsigned ones need a post-install `xattr` quarantine removal, which it says may stop working. https://goreleaser.com/customization/homebrew_casks/ . Builders listed: Go, Bun, Node, Rust, Zig, Deno, Python, UV, Poetry, and "Import pre-built binaries"; no C or C++ builder. https://goreleaser.com/customization/builds/ . CONFIRMED. | No. It only publishes prebuilt archives as casks, which loses `service do` (section 2) and the source-build model. The `prebuilt` builder could in principle carry a CMake binary but I could not read its page. |
| cargo-dist | Rust-centred; its Homebrew installer writes a formula that "fetch[es] your prebuilt archives", needs a PAT as `HOMEBREW_TAP_TOKEN` and a `homebrew-tap` repo; "No source-build formulae and no Cask support." https://axodotdev.github.io/cargo-dist/book/installers/homebrew.html . CONFIRMED. | No: wrong language and prebuilt-only. Lucarne uses its output (section 11). |

## 8. Privacy permissions (TCC) under each option

Foldaway's job runs from launchd and needs the Downloads folder. This is the one place the evidence is third-hand, so
read it as a risk to test, not a settled fact.

- CONFIRMED (a report, not Apple): a Homebrew-installed CLI whose binary is only linker-signed "has no bundle
  identifier and no Team ID, `tccd` can only key the grant by path and by the cdhash of that exact build... Any new build
  has a new cdhash, so the stored code requirement never matches again." The same report says TCC stores the resolved
  path (`.../Cellar/multica/<version>/bin/multica`, because `bin/` is a symlink), and that pointing the service at the
  stable `opt/` path "wouldn't help" because the kernel resolves the symlink and the grant is also tied to the cdhash.
  https://github.com/multica-ai/multica/issues/8720 . More of the same: https://nick-liu.com/posts/tcc-cdhash-trap/ ,
  https://github.com/arnon-innovation/mac-mouse-controller/issues/4 ,
  https://claudeissues.com/issue/55661-macos-full-disk-access-revoked-on-every-homebrew-update-binary-needs-fda-entitle .
- **Consequence (GUESS, but it contradicts a comment in the formula):** the formula says the `opt/` path means
  "any macOS permission tied to the path survive[s] `brew upgrade`." The reports above say a new build gets a new
  cdhash and is asked again, whatever path launchd uses. Keeping the service on `opt_bin` is still right (a stable plist
  survives upgrades; yabai's upgrade note says "remove old service file because homebrew changes binary path" when it
  used a versioned path: https://github.com/asmvik/yabai/wiki/Installing-yabai-(latest-release) ), but do not promise
  users the Downloads grant sticks. **Test it once before v0.1:** install 0.1.0, grant Downloads, upgrade to 0.1.1, see
  whether macOS asks again.
- **No distribution option fixes this by itself.** Source build, bottle and (per the same reports) an unsigned cask all
  produce a binary with no stable signing identity. Homebrew's own bottle step re-signs ad hoc (`keg.rb`, section 2).
  SketchyBar's formula signs ad hoc on purpose after building: `codesign --force -s -`
  (https://github.com/FelixKratz/homebrew-formulae/blob/main/sketchybar.rb). CONFIRMED.
- **What would fix it:** signing the binary with a Developer ID certificate (same identifier and Team ID every release)
  so the grant keys on identity, not on the build. The multica report calls this "the only real fix." GoReleaser's docs
  note "Apple charges a yearly fee." A cask or a hand-made release archive is the only route that can carry such a binary
  (formula bottles are re-signed by Homebrew, GUESS: that would replace your signature on relocation only when
  Homebrew has to patch the file, per `keg.rb`).
- **Mitigation without paying:** foldaway already has `foldaway status`; make it say "Downloads access was lost after an
  upgrade, run `foldaway ...` once" (GUESS: a design idea, not researched).

## 9. Option 6: casks for CLI binaries

- **Is it recommended for CLIs?** Homebrew says no for open source CLIs: "Use a formula for open source command-line
  software ... that Homebrew can build from source. Use a cask for native macOS applications and for proprietary or
  supported binary-only software" (`Adding-Software-to-Homebrew.md`); "Open-source command-line-only software normally
  belongs in homebrew/core as a formula built from source" (`Acceptable-Casks.md`). CONFIRMED. A cask can install a CLI
  through the `binary` stanza (`Cask-Cookbook.md` line 165), and third-party taps do this (goreleaser/homebrew-tap has
  `Casks/goreleaser.rb`: https://github.com/goreleaser/homebrew-tap).
- **Gatekeeper:** "Homebrew applies macOS quarantine attributes to Cask downloads so Gatekeeper performs these
  checks"; official casks must pass Gatekeeper and Homebrew "deprecates, disables and eventually removes" those that
  fail (`Homebrew-Security-and-Supply-Chain.md` lines 227-239; `Acceptable-Casks.md` line 35). CONFIRMED. For an
  unsigned binary in a third-party tap, GUESS: the quarantine flag still applies and macOS blocks first launch; GoReleaser's own docs
  show an `xattr` quarantine-removal hook and warn it may stop working. Formulae built from source on the user's Mac are
  not quarantined, which is why monctl's README says "Homebrew builds monctl on your Mac, so macOS does not block it"
  (https://github.com/utkudarilmaz/monctl#readme).
- **`brew services`:** not supported for casks (section 2). A cask could ship its own plist and ask users to `launchctl load`
  it: possible, but you lose the one-command `brew services start`.
- **Notarisation:** needs an Apple Developer account (yearly fee), `codesign` with a Developer ID, `notarytool`, and a
  stapled or online-checked ticket for a bare Mach-O (GUESS on the exact steps; not researched).
- **Release work:** build, sign, notarise, zip, upload to a GitHub Release, update cask sha256. More than any option above.

## 10. Summary table

| | Install command | Release work per version | `brew upgrade` | `brew services` | TCC |
|---|---|---|---|---|---|
| 1. Separate tap | `brew install danh295/foldaway/foldaway` | bump formula, tag, push (2 repos; automatable by `autobump.yml`) | yes | yes | per-build grant, see 8 |
| 2. Formula in main repo | `brew tap Danh295/foldaway <url>` + `brew install ...` | tag + one workflow commit (omlx style) | yes | yes | same |
| 3. homebrew-core | `brew install foldaway` | Homebrew bumps; you review PRs | yes | yes | same |
| 4. Bottles in a tap | same as 1 | adds PR, test-bot wait, `pr-pull` | yes | yes | same, bottle is re-signed ad hoc |
| 5. Automation | n/a (a release tool) | cuts steps; GoReleaser and cargo-dist do not fit | n/a | n/a | n/a |
| 6. Cask, prebuilt | `brew install --cask danh295/foldaway/foldaway` | build, sign, notarise, upload, edit cask | yes | **no** | only option that can use a stable Developer ID |

## 11. What similar projects do right now

All CONFIRMED from the repos (2026-12-03). Stars are from the GitHub API.

| Project | Stack, service? | Where the formula lives | README install | Bottles |
|---|---|---|---|---|
| [jundot/omlx](https://github.com/jundot/omlx) (24k) | Python, `service do` | `Formula/omlx.rb` in the main repo | `brew tap jundot/omlx https://github.com/jundot/omlx` then `brew install jundot/omlx/omlx`; update workflow on release | none |
| [utkudarilmaz/monctl](https://github.com/utkudarilmaz/monctl) (9) | Go built from source, `service do` | `Formula/monctl.rb` in the main repo | `brew tap ... <url>`, `brew trust utkudarilmaz/monctl`, `brew install monctl`, `brew services start monctl` | none |
| [tuchg/Lucarne](https://github.com/tuchg/Lucarne) (344) | Rust, `service do`; prebuilt cargo-dist archives, with `head` building from source | `Formula/lucarned.rb` in the main repo | `brew tap tuchg/Lucarne <url>`, `brew install lucarned`, `brew services start lucarned` | none |
| [khoi/sand](https://github.com/khoi/sand) (70) | Swift from source, `service do` | `Formula/sand.rb` in the main repo and copied to a separate `khoi/homebrew-sand` tap by a tag workflow | `brew trust`, `brew tap khoi/sand`, `brew install sand` | yes, own workflow, GitHub Releases |
| [PhantomYdn/hark](https://github.com/PhantomYdn/hark) (25) | Swift | `Formula/` in the main repo | `brew tap PhantomYdn/hark <url>`; README says stars "help it qualify for a tap-free `brew install`" (i.e. core) | not checked |
| [asmvik/yabai](https://github.com/asmvik/yabai) (30k, formerly koekeishiya) and skhd (8k) | C, services | separate tap `asmvik/homebrew-formulae` (`Formula/yabai.rb`, `skhd.rb`; the yabai wiki and skhd README give `brew install asmvik/formulae/skhd`) | one line | none seen |
| [FelixKratz/SketchyBar](https://github.com/FelixKratz/SketchyBar) (12.7k) | C, builds with `make` | separate tap `FelixKratz/homebrew-formulae` (`sketchybar.rb`, tag tarball, `codesign -s -` in `install`) | via that tap | none seen |
| [goreleaser/goreleaser](https://github.com/goreleaser/goreleaser) | Go, prebuilt | separate `goreleaser/homebrew-tap` with `Casks/` and `Formula/` | cask | n/a |

Reading: for small and mid-size projects with a `service do`, **the formula in the main repo with a URL tap is the
most common pattern in this sample (4 of 8)**, a separate tap is what the older, bigger C projects use, and nobody in
the sample uses bottles unless they wrote the workflow themselves. This is a small convenience sample, not a survey.

## What this means for foldaway

Ranked, for 2-3 first users and a 1-2 month budget:

1. **Option 1, a separate `homebrew-foldaway` tap, with no bottles (keep the current plan).** Reason: the install is one
   standard line (`brew install danh295/foldaway/foldaway`, which also satisfies tap trust), the README stays short, and
   it is what a later core submission would replace without changing the user's command much. Trade-off: two repos and a
   copy step. Cheap fix: use `brew tap-new --no-git` only for its `autobump.yml`, or write one workflow in the main repo that
   copies `foldaway.rb` into the tap on tag (khoi/sand does this). Skip `publish.yml` and bottles: a source build
   measured 25 s on CI.
2. **Option 2, formula in the main repo with the omlx-style update workflow,** if the second repo and token feel like
   overhead. One repo, one tag, the formula already lives at `packaging/homebrew/` (move or copy it to `Formula/`).
   Trade-off: two-command install with a long URL, and every user's `brew update` pulls the whole project.
3. **Later: homebrew-core,** once the repo has a tag, is at least 30 days old, and either hits 225 stars / 90 forks / 90
   watchers (self-submitted) or someone else submits it at 75 / 30 / 30. Do not plan around it.
4. **Not now: casks, GoReleaser, cargo-dist, bottles.** Casks lose `brew services` and need a paid Apple signing step; GoReleaser
   formulas are deprecated and it has no C++ builder; cargo-dist is for Rust; bottles save about 20 s.

**Before v0.1 ships, test the permission claim,** because it affects what the formula comment and caveats promise:
install 0.1.0, grant Downloads, upgrade to 0.1.1, see if macOS asks again. If it does, change the formula's service comment
(it currently says the permission survives `brew upgrade`) and have `foldaway status` say what happened.

**What would change the ranking:**
- The Downloads grant is lost on every upgrade and users complain: sign and notarise a binary and move to a cask (option
  6), accepting no `brew services` (ship a plist and a `foldaway service install` command instead), or keep the formula
  and accept the prompt.
- Real users on older macOS or slow Macs say the install is too slow: add bottles (option 4); `tap-new` already
  generates what is needed.
- The project passes the core thresholds: submit to homebrew-core and retire the tap.
- Homebrew changes tap trust again, or `brew services` gains cask support: re-read sections 2 and 9.
