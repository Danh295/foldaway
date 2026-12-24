# typed: strict
# frozen_string_literal: true

# The formula for the tap repository (github.com/Danh295/homebrew-foldaway, as Formula/foldaway.rb). It is kept here,
# next to the code it builds, and copied into the tap at each release: see RELEASING.md in this folder.
#
# Homebrew builds with no network, but CMake fetches the dependencies when it configures. So each one is a resource
# below, pinned to the same revision as cmake/Dependencies.cmake, unpacked before the build and handed to CMake
# through FETCHCONTENT_SOURCE_DIR_<NAME>. GoogleTest is not needed: an optimised build has no tests.
class Foldaway < Formula
  desc "Tidies your Downloads once you're done with them and puts anything back"
  homepage "https://github.com/Danh295/foldaway"
  url "https://github.com/Danh295/foldaway/archive/refs/tags/v0.1.1.tar.gz"
  # Filled in at release time from the tagged tarball (RELEASING.md, step 4).
  sha256 "84ba3bf35bcf98bd116263dcce87949afa19e045e7781a4aa9b31d9dedd80e6b"
  license "MIT"

  depends_on "cmake" => :build
  depends_on :macos

  # CLI11 v2.7.2 (the tag points at commit cbd58a3696887b34c70949aef21a71735a0c2ad5, the pin in Dependencies.cmake)
  resource "cli11" do
    url "https://github.com/CLIUtils/CLI11/archive/refs/tags/v2.7.2.tar.gz"
    sha256 "46eef3101da70852ec7af026e09d485ccee81813331c8c6052d39344443b83da"
  end

  # toml++ v3.4.0 (commit 30172438cee64926dc41fdd9c11fb3ba5b2ba9de)
  resource "tomlplusplus" do
    url "https://github.com/marzer/tomlplusplus/archive/refs/tags/v3.4.0.tar.gz"
    sha256 "8517f65938a4faae9ccf8ebb36631a38c1cadfb5efa85d9a72e15b9e97d25155"
  end

  # FTXUI v7.0.3 (commit f921fad208912747c17d129a8ef75ec7624b6eec)
  resource "ftxui" do
    url "https://github.com/ArthurSonzogni/FTXUI/archive/refs/tags/v7.0.3.tar.gz"
    sha256 "e7c62ffe19009759821b4f0f8df7f2a6fb83784c3a9f1477d81f56d3ee723c88"
  end

  # SQLite 3.54.1 amalgamation (the same file and hash as Dependencies.cmake)
  resource "sqlite-amalgamation" do
    url "https://www.sqlite.org/2026/sqlite-amalgamation-3540100.zip"
    sha256 "0a9c8e34352dad46006aa82836d5383bff9dc6bc9ce5a60553c05aa30e6ad1f9"
  end

  def install
    deps = buildpath/"deps"
    resource("cli11").stage(deps/"cli11")
    resource("tomlplusplus").stage(deps/"tomlplusplus")
    resource("ftxui").stage(deps/"ftxui")
    resource("sqlite-amalgamation").stage(deps/"sqlite")

    # std_cmake_args builds Release (optimised, so the test hooks are never compiled in) and makes Homebrew refuse
    # any FetchContent dependency that is not handed over here, so a pin added to Dependencies.cmake without a
    # resource fails the build instead of reaching the network.
    system "cmake", "-S", ".", "-B", "build",
           "-DFETCHCONTENT_FULLY_DISCONNECTED=ON",
           "-DFETCHCONTENT_SOURCE_DIR_CLI11=#{deps}/cli11",
           "-DFETCHCONTENT_SOURCE_DIR_TOMLPLUSPLUS=#{deps}/tomlplusplus",
           "-DFETCHCONTENT_SOURCE_DIR_FTXUI=#{deps}/ftxui",
           "-DFETCHCONTENT_SOURCE_DIR_SQLITE_AMALGAMATION=#{deps}/sqlite",
           *std_cmake_args
    system "cmake", "--build", "build"
    bin.install "build/foldaway"
  end

  # Every 30 minutes, through opt_bin: the opt/ path keeps the service's path the same across upgrades. Whether the
  # macOS Downloads grant survives an upgrade is checked by hand (manual-check-wizard.sh, stage "Does a real Homebrew
  # upgrade keep the grant?"). A scheduled run never asks a question. It prints the Receipt when it moves files and
  # the problem when one happens, so the log is a plain history of what the timer did; `foldaway status` also shows
  # the last error.
  # The launchd label is pinned to Homebrew's current default, because `foldaway status` asks launchd for it by name
  # (kServiceLabel in src/service_check.hpp); Homebrew before 6.0.22 would otherwise use its older default name.
  service do
    name macos: "sh.brew.foldaway"
    run [opt_bin/"foldaway", "run", "--scheduled"]
    run_type :interval
    interval 1800
    log_path var/"log/foldaway.log"
    error_log_path var/"log/foldaway.log"
  end

  def caveats
    <<~EOS
      Set up once, then start the timer:
        foldaway start
        brew services start foldaway
      macOS asks once whether foldaway may read your Downloads folder. If the timer does nothing,
      `foldaway status` says why.
    EOS
  end

  test do
    assert_match version.to_s, shell_output("#{bin}/foldaway --version")

    # Homebrew runs this with HOME set to testpath, so nothing here touches the real home folder.
    (testpath/"Downloads").mkpath
    (testpath/"Downloads/report.pdf").write "x"
    output = shell_output("#{bin}/foldaway rules check")
    assert_match "is valid", output
    assert_path_exists testpath/".config/foldaway/rules.toml"

    # A file that just arrived is not idle yet, so a dry run leaves it alone and says why.
    output = shell_output("#{bin}/foldaway run --dry-run")
    assert_match "report.pdf: left alone, not idle yet", output
    assert_path_exists testpath/"Downloads/report.pdf"
  end
end
