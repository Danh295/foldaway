The skeleton is clear and mostly meets ticket 01. I found no high-severity defect in the help/version implementation. The main issues are harness failure handling, sanitizer enforcement, and a partial isolation requirement.

Reviewed `git diff c6763ba...HEAD`, both commits, all changed files in full, the ticket, `CLAUDE.md`, `GLOSSARY.md`, all ADRs, and the research synthesis. No files were modified; the working tree remained clean.

**Validation limit:** configuring `/tmp/stowaway-review-01` failed because this session prohibits filesystem writes. Clean configure/build/test results and the deliberately failing CI demonstration are **UNVERIFIED**. Existing dependency checkouts match all three declared Git SHAs, and the existing SQLite archive matches its declared SHA-256; these do not establish fresh-download availability.

## 1. General review

The implementation has an appropriate structure for this stage:

- `main` delegates to a small CLI function with injectable output streams.
- CLI11 handles parsing, help, version, and errors. The reversed argument vector is intentional and matches the pinned CLI11 API.
- Four tests cover version, no-argument help, an invalid option, and sandbox layout/cleanup.
- macOS CI enables both sanitizers and invokes CTest without suppressing failures.
- Commands are documented, and dependency revisions are immutable.

Naming is understandable. There is no reason to introduce the planned domain modules before their behavior exists.

**G1 — Medium: the temporary database requirement is only partially implemented.**  
**Location:** [tests/harness.hpp:25](/Users/danny/Documents/Github/file-sorter/tests/harness.hpp:25), [tests/harness.cpp:46](/Users/danny/Documents/Github/file-sorter/tests/harness.cpp:46).

**Evidence:** ticket 01 describes running against “a temporary folder and a temporary database location.” The harness provides a database pathname, but passes neither that pathname nor a home override to the child. Changing its working directory does not redirect the documented home-based configuration/database locations.

**Scenario:** once a command initializes configuration or SQLite, using this harness unchanged can access the real home directory. Current help/version commands do not exhibit that problem.

**Fix:** implement child-only home/path isolation before introducing those commands. Alternatively, explicitly amend ticket 01 to distinguish provisioning a pathname from actually directing the program to it. `CLAUDE.md` and the added ticket 02/05 criteria already acknowledge the deferral accurately.

**Acceptance evidence:** the workflow should propagate an ordinary failed GoogleTest through CTest, but an actual deliberately failing CI run is **UNVERIFIED**. Record that demonstration without retaining a permanently failing test.

## 2. Bugs

### B1 — Medium: UBSan diagnostics need not fail CI

**Location:** [CMakeLists.txt:15](/Users/danny/Documents/Github/file-sorter/CMakeLists.txt:15), [.github/workflows/ci.yml:17](/Users/danny/Documents/Github/file-sorter/.github/workflows/ci.yml:17).

**Evidence:** `-fsanitize=undefined` enables recoverable checks without configuring them to terminate.

**Failing scenario:** signed overflow in the test-process harness prints a UBSan diagnostic, execution continues, and all assertions pass. CTest returns success; `--output-on-failure` need not expose the successful test’s diagnostic. Child-process stderr assertions catch some cases, but do not protect the test process itself. Clang documents this recovery behavior. [UBSan documentation](https://clang.llvm.org/docs/UndefinedBehaviorSanitizer.html)

**Fix:** add `-fno-sanitize-recover=undefined` to sanitized compilation, or consistently set `UBSAN_OPTIONS=halt_on_error=1` for test execution.

### B2 — Medium: exceptional paths leak descriptors and can leave children unreaped

**Location:** [tests/harness.cpp:30](/Users/danny/Documents/Github/file-sorter/tests/harness.cpp:30), [tests/harness.cpp:41](/Users/danny/Documents/Github/file-sorter/tests/harness.cpp:41), [tests/harness.cpp:63](/Users/danny/Documents/Github/file-sorter/tests/harness.cpp:63).

**Evidence:** descriptors have no owning guard. The second `pipe` failing leaks the first pair; `fork` failing leaks both pairs. Vector allocations after pipe creation can throw. Output-string allocation after `fork` can throw before descriptors are closed or the child is reaped.

**Failing scenario:** descriptor exhaustion lets the first pipe succeed and the second fail. Retrying leaves two more descriptors open each time. An allocation failure while capturing output can abandon a running child, which can subsequently become a zombie.

**Fix:** immediately put descriptors into scoped owners. Build argument storage before acquiring pipes, and give the parent a child guard that guarantees termination/reaping on exceptional exits.

Ticket 01 explicitly defers these failures, but that does not remove the defects.

### B3 — Medium: I/O and wait failures can produce misleading results

**Location:** [tests/harness.cpp:57](/Users/danny/Documents/Github/file-sorter/tests/harness.cpp:57), [tests/harness.cpp:61](/Users/danny/Documents/Github/file-sorter/tests/harness.cpp:61), [tests/harness.cpp:73](/Users/danny/Documents/Github/file-sorter/tests/harness.cpp:73).

**Evidence:**

- Every negative `read` result is treated as EOF.
- A non-`EINTR` polling failure silently leaves the drain loop and proceeds to blocking `waitpid`.
- A non-`EINTR` `waitpid` failure still interprets the initially zero status, reporting exit status zero.

**Failing scenarios:** an interrupted read silently truncates capture; a polling failure followed by a child filling an undrained pipe can deadlock; another child reaper consuming this child’s status makes `waitpid` return `ECHILD`, which the harness reports as success.

**Fix:** retry interrupted operations, distinguish EOF from errors, and report failures explicitly. Only decode status after `waitpid` returns the requested PID. On capture failure, terminate/reap the child rather than waiting while its output remains undrained. These distinctions follow the documented syscall contracts. [Apple `read`](https://developer.apple.com/library/archive/documentation/System/Conceptual/ManPages_iPhoneOS/man2/read.2.html), [Apple `waitpid`](https://developer.apple.com/library/archive/documentation/System/Conceptual/ManPages_iPhoneOS/man2/wait.2.html)

### B4 — Medium: subprocess execution has no bounded completion

**Location:** [tests/harness.cpp:57](/Users/danny/Documents/Github/file-sorter/tests/harness.cpp:57), [tests/harness.cpp:73](/Users/danny/Documents/Github/file-sorter/tests/harness.cpp:73), [tests/CMakeLists.txt:9](/Users/danny/Documents/Github/file-sorter/tests/CMakeLists.txt:9).

**Evidence:** both polling and waiting can block indefinitely; no project-specific CTest timeout is configured.

**Failing scenario:** a regression loops before closing stdout/stderr, leaving the test blocked until an external timeout or manual termination. Closing the streams before looping instead blocks `waitpid`.

**Fix:** apply one monotonic deadline across capture and waiting, then terminate and reap the child with captured diagnostics. Also set a generous CTest timeout as an outer safeguard, for example `gtest_discover_tests(... PROPERTIES TIMEOUT 30)`. A CTest timeout does not replace harness cleanup. [CTest `TIMEOUT`](https://cmake.org/cmake/help/latest/prop_test/TIMEOUT.html)

This is explicitly deferred in the ticket; it remains a known harness limitation.

### B5 — Low: redirection assumes standard descriptors are already open

**Location:** [tests/harness.cpp:43](/Users/danny/Documents/Github/file-sorter/tests/harness.cpp:43).

**Evidence:** the child duplicates output descriptors onto 1 and 2, then unconditionally closes every original pipe descriptor.

**Failing scenario:** launch the test executable with stdout closed. The first pipe can receive descriptor 1. After `dup2` redirects stdout, the close loop closes descriptor 1 again, destroying the redirection. `dup2` failures are also unchecked.

**Fix:** ensure pipe descriptors are above 2 before constructing redirections, check/retry `dup2`, and close only descriptors that are not the final standard streams. [Apple `dup2`](https://developer.apple.com/library/archive/documentation/System/Conceptual/ManPages_iPhoneOS/man2/dup.2.html)

### B6 — Low: SQLite archive timestamps can defeat incremental rebuilds

**Location:** [cmake/Dependencies.cmake:24](/Users/danny/Documents/Github/file-sorter/cmake/Dependencies.cmake:24).

**Evidence:** `DOWNLOAD_EXTRACT_TIMESTAMP TRUE` preserves archived timestamps, overriding the safer extraction-time behavior.

**Failing scenario:** update the SQLite URL/hash in an existing build directory. If the replacement source’s archived timestamp predates the existing object, the build can retain the old SQLite object despite changed source.

**Fix:** remove the option—CMake 3.28 selects the new policy behavior—or set it to `FALSE`. This is an incremental dependency-update issue, not a clean-build failure. [CMake CMP0135](https://cmake.org/cmake/help/v3.28/policy/CMP0135.html)

No ordinary-path race or undefined behavior was found in the current CLI. Draining stdout and stderr together avoids the common sequential-pipe deadlock.

## 3. Coding standards

**Repository standards:** no additional hard violation found. C++20 is enforced, domain wording is consistent, and nothing bypasses the future Mover/Database boundaries. The move, recovery, and exclusive-rename ADRs have no applicable behavior yet. Fetching TOML and SQLite now is ticket scope, not speculative generality.

**Core Guidelines findings:**

- **Medium — B2**, `tests/harness.cpp:30–63`: manual resource ownership conflicts with **R.1**, **R.12**, and **E.6**. Evidence, failing scenarios, and the scoped-owner fix are above. [Core Guidelines: resource management](https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines#Rr-raii)
- **Low — constructor exception cleanup**, [tests/harness.cpp:18](/Users/danny/Documents/Github/file-sorter/tests/harness.cpp:18): after successful `mkdtemp`, `canonical` or `create_directory` can throw. The `Sandbox` destructor then never runs, leaving the temporary directory. For example, disk exhaustion can allow creation of the root but prevent creation of Downloads. **Fix:** hold a temporary directory cleanup guard until construction completes. This follows **E.6**. [Core Guidelines: exception-safe ownership](https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines#Re-raii)

The use of `std::span`, explicit stream parameters, reference-catching, and nonthrowing error-code cleanup is otherwise appropriate.

## 4. Simplifications

**S1 — Low: stop exposing implementation-only dependencies.**  
**Location:** [CMakeLists.txt:26](/Users/danny/Documents/Github/file-sorter/CMakeLists.txt:26).

**Evidence:** `cli.hpp` exposes neither CLI11 types nor `version.hpp`, yet CLI11 and the generated include directory propagate to consumers.

**Fix:** keep `src` public, make the generated include directory private, and link `CLI11::CLI11` privately. This reduces consumer requirements without changing behavior; CMake explicitly distinguishes implementation dependencies from public usage requirements. [CMake `target_link_libraries`](https://cmake.org/cmake/help/v3.28/command/target_link_libraries.html)

Beyond that, no substantial deletion is justified. Keep the core library boundary, dependency declarations, and subprocess tests. Replacing the tiny version macro with a different representation would have little practical value here.

## 5. Optimizations

**O1 — Low: GoogleMock is built but unused.**  
**Location:** [cmake/Dependencies.cmake:26](/Users/danny/Documents/Github/file-sorter/cmake/Dependencies.cmake:26).

**Evidence:** the pinned GoogleTest project defaults `BUILD_GMOCK` to `ON`; the existing generated build graph includes `gmock` and `gmock_main`. Tests link only `GTest::gtest_main`.

**Fix:** set `BUILD_GMOCK OFF` before `FetchContent_MakeAvailable`. This removes compilation and archiving of two unused targets. The reduction is certain; elapsed-time savings are unmeasured. [GoogleTest build instructions](https://github.com/google/googletest/blob/main/googletest/README.md)

**O2 — Low: every fresh CI job fetches the same dependencies again.**  
**Location:** [.github/workflows/ci.yml:12](/Users/danny/Documents/Github/file-sorter/.github/workflows/ci.yml:12), [cmake/Dependencies.cmake:6](/Users/danny/Documents/Github/file-sorter/cmake/Dependencies.cmake:6).

**Evidence:** no cache is configured, and three Git dependencies are cloned without shallow fetching.

**Fix:** consider commit-addressed archives with verified hashes, or cache dependency downloads/sources keyed by the dependency declarations. Avoid restoring compiler outputs without toolchain/configuration keys. Warm runs can avoid repeated transfers; net time savings are **UNVERIFIED**. GitHub documents fresh-runner dependency download overhead and cache keys. [Caching overview](https://docs.github.com/en/actions/concepts/workflows-and-actions/dependency-caching), [cache reference](https://docs.github.com/en/actions/reference/workflows-and-actions/dependency-caching)

Do **not** simply add `GIT_SHALLOW TRUE` to the current declarations: CMake documents that shallow fetching does not support commit hashes as `GIT_TAG`. [CMake Git download options](https://cmake.org/cmake/help/v3.28/module/ExternalProject.html#git)

No runtime optimization is warranted for a help/version program. Removing sanitizer coverage would contradict the ticket. Sanitizers have documented overhead, but project-specific build/test costs are unmeasured. [Clang ASan](https://clang.llvm.org/docs/AddressSanitizer.html)

## 6. Best practices

**BP1 — Low: checkout is pinned to a mutable tag.**  
**Location:** [.github/workflows/ci.yml:11](/Users/danny/Documents/Github/file-sorter/.github/workflows/ci.yml:11).

**Evidence:** `actions/checkout@v4` can resolve to different code without a repository change.

**Scenario:** the upstream tag moves, changing checkout behavior for the same Stowaway commit.

**Fix:** use a reviewed full commit SHA with a version comment. GitHub identifies full-length SHAs as immutable action references. [GitHub secure-use guidance](https://docs.github.com/en/actions/reference/security/secure-use)

The remaining setup is generally sound:

- **Modern CMake:** shared warning options use an interface target, and targets link named dependencies. Directory-scoped sanitizer flags work for this standalone project and intentionally exclude previously created dependency targets. A sanitizer interface target would make ownership more explicit as the project grows, but is not a current correctness requirement. [Target compile options](https://cmake.org/cmake/help/v3.28/command/target_compile_options.html)
- **Dependency pinning:** full Git SHAs and SQLite’s content hash are appropriate. Retain them; fix the extraction-timestamp issue in B6. [FetchContent documentation](https://cmake.org/cmake/help/v3.28/module/FetchContent.html)
- **Sanitizer flags:** compilation and executable linking both receive sanitizer flags, and frame pointers are retained. That matches Clang’s documented setup; add fatal UBSan handling from B1. Header-only dependency code compiled into project translation units is also instrumented. [ASan usage](https://clang.llvm.org/docs/AddressSanitizer.html)
- **Warnings:** `-Wall -Wextra -Wpedantic -Werror` is reasonable for this Apple-clang project. I found no demonstrated need to weaken it or add cross-platform compiler branches.
- **GoogleTest:** `GTest::gtest_main` and `gtest_discover_tests` are appropriate. Discovery enumerates compiled tests and registers individual CTest cases. Existing `EXPECT_*` use is reasonable because subsequent checks remain meaningful. [CMake GoogleTest integration](https://cmake.org/cmake/help/v3.28/module/GoogleTest.html), [GoogleTest assertions](https://google.github.io/googletest/primer.html#assertions)
- **Runner pinning:** `macos-15` selects a specific OS generation and is currently an arm64 runner label. It does not freeze the complete image/toolchain or validate Intel support. Neither an Intel matrix nor an older deployment target is required by this ticket. [GitHub runner reference](https://docs.github.com/en/actions/reference/runners/github-hosted-runners)
- **macOS subprocess portability:** the `fork` rationale is supported by the installed Apple SDK: standard `posix_spawn_file_actions_addchdir` starts at macOS 26; `_np` starts at 10.15 and is deprecated at 26. Keeping `fork` is reasonable. Execution on macOS 15 remains **UNVERIFIED**.
- **Harness design:** constructing argument storage before `fork`, using `execv` without a shell, and using `_exit` on child failures are sensible choices. Prioritize reliable ownership, diagnostics, deadlines, and isolation over adding abstraction layers.

## Prioritized top five

1. **Make UBSan errors fail tests and CI** — B1.
2. **Guarantee descriptor cleanup and child reaping** — B2, including constructor cleanup.
3. **Handle read/poll/wait errors without false success or deadlock** — B3.
4. **Bound subprocess execution and add an outer CTest timeout** — B4.
5. **Resolve ticket 01’s isolation gap before configuration/database commands land** — G1.

Standards axis: no additional repository-rule violations; resource ownership is the main Core Guidelines issue. Spec axis: one partial isolation requirement, with clean-build and deliberately failing CI acceptance evidence unverified.