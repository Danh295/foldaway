# Releasing foldaway through the Homebrew tap

The formula lives here (`packaging/homebrew/foldaway.rb`) and is copied into the tap repository
`github.com/Danh295/homebrew-foldaway` as `Formula/foldaway.rb`. Users install with the fully qualified name, which taps the repository and trusts that one
formula (Homebrew asks for trust before installing from a non-official tap):

```
brew install danh295/foldaway/foldaway
foldaway start
brew services start foldaway
```

## One-time setup

1. The source repository `Danh295/foldaway` must be **public**: Homebrew downloads the release tarball without
   signing in to GitHub, so a private repository's tarball cannot be fetched.
2. Create an empty public repository named `homebrew-foldaway` (the `homebrew-` prefix is how `brew tap danh295/foldaway`
   finds it). Add a `Formula/` folder and a short README with the install lines above.

## Each release

1. **Version.** Set `project(foldaway VERSION X.Y.Z ...)` in `CMakeLists.txt`; `foldaway --version` prints it and the
   formula's `test do` block checks it. Commit on `main`.
2. **Checks.** CI (`ci.yml`) is green, and the `homebrew` workflow (`.github/workflows/homebrew.yml`) is green on the
   same commit: it builds, tests and audits the formula from that commit's source in a throwaway tap.
3. **Tag.** `git tag -a vX.Y.Z -m "foldaway X.Y.Z"` and `git push origin vX.Y.Z`. GitHub then serves the tarball at
   `https://github.com/Danh295/foldaway/archive/refs/tags/vX.Y.Z.tar.gz`. (A GitHub Release page is optional; the tag
   alone makes the tarball.)
4. **Checksum.** Download the tarball and hash it:
   ```
   curl -sSfL -o foldaway.tar.gz https://github.com/Danh295/foldaway/archive/refs/tags/vX.Y.Z.tar.gz
   shasum -a 256 foldaway.tar.gz
   ```
5. **Formula.** In `packaging/homebrew/foldaway.rb`, set `url` to that tarball and `sha256` to the hash (the line at two
   spaces' indent, not a resource's). Commit on `main`. Copy the file to the tap as `Formula/foldaway.rb`, commit and
   push the tap.
6. **Try it.** On a Mac: `brew update && brew upgrade foldaway` (or `brew install danh295/foldaway/foldaway`), then
   `brew test foldaway` and `brew audit --strict danh295/foldaway/foldaway`. For v0.1, run
   `packaging/homebrew/manual-check-wizard.sh` on a Mac that is not the development machine and paste its results
   into ticket 16.

## When a dependency pin changes

`cmake/Dependencies.cmake` and the formula's `resource` blocks must name the same sources. Homebrew builds with no
network and refuses any FetchContent dependency the formula does not hand over, so a missing resource fails the build
rather than fetching something unpinned.

1. Change the pin in `cmake/Dependencies.cmake` (a commit hash for CLI11, toml++ and FTXUI, a URL and SHA256 for SQLite).
2. In the formula, point the matching `resource` at the tag's tarball and check the tag is that commit:
   `git ls-remote https://github.com/CLIUtils/CLI11.git 'refs/tags/vA.B.C^{}'` prints the commit an annotated tag
   points at (FTXUI's tags are plain: leave out `^{}`). Hash the tarball with `shasum -a 256` as in step 4, and update the comment above the resource.
3. Update the list of pins in the `homebrew` workflow's first step, which checks both files name them.
4. A new dependency needs a new `resource`, a `stage` line in `install` and a `-DFETCHCONTENT_SOURCE_DIR_<NAME>=`
   argument, where `<NAME>` is the `FetchContent_Declare` name in capitals. GoogleTest needs none: it is fetched only
   where the tests are built, never in Homebrew's Release build.

## The service

`brew services start foldaway` loads the launchd job `sh.brew.foldaway`. The formula pins that label, and
`foldaway status` asks launchd for it by name, so change `kServiceLabel` in `src/service_check.hpp` with it. The job
runs `$(brew --prefix)/opt/foldaway/bin/foldaway run --scheduled` every 1800 seconds. The `opt/` path stays the same
across upgrades; whether the macOS Downloads grant survives an upgrade is not known yet and is checked by hand
(`manual-check-wizard.sh`, stage "Does a real Homebrew upgrade keep the grant?"). Output goes to
`$(brew --prefix)/var/log/foldaway.log`: a scheduled run prints the Receipt when it moves files and the problem when one
happens, so the log is a plain history of what the timer did. `foldaway status` also shows the last error.
