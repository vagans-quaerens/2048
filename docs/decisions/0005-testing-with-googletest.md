# 0005 - GoogleTest for unit tests

## Context

The original tests are self-contained executables that use `assert` for all
checks. CTest registers one executable per test file, so CMakeLists.txt changes
whenever a new test executable is added, and Release builds compile test
assertions out because of `NDEBUG`. The test suite is still small, but future
game, platform-input, and tooling tests will benefit from a standard framework
with per-case reporting and assertions that stay active in Release builds.

## Decision

- Fetch GoogleTest with CMake `FetchContent`, pinned to release v1.18.0 by URL
  and SHA-256 hash. It is a test-only dependency and is not vendored into the
  repository. `INSTALL_GTEST` and `BUILD_GMOCK` are disabled, and
  `gtest_force_shared_crt` is enabled for MSVC compatibility.
- Guard the test build with `BUILD_TESTING AND NOT ANDROID`, so desktop builds
  keep tests enabled by default while Android builds do not fetch or compile
  GoogleTest.
- Use a single `game2048_tests` executable containing all unit test sources and
  link it against `GTest::gtest_main`. Register individual test cases with
  `gtest_discover_tests(... DISCOVERY_MODE PRE_TEST)` so CTest reports every
  `TEST()` separately.
- Migrate the existing game and start-option tests mechanically to GoogleTest
  without changing what they check. New test files continue to be listed
  explicitly in `CMakeLists.txt`; no source globbing is used.
- Keep the tests split into suites by module (`GameTest`,
  `StartOptionsTest`). Fixtures, parameterized tests, and other GoogleTest
  features can be adopted later when a test needs them.

## Consequences

- Assertions run in Release as well as Debug builds, and CI logs show each
  failing case individually.
- Adding a `TEST()` to an existing test file does not require a CMake edit.
  Adding a new test source file still requires adding it to the
  `game2048_tests` target.
- A fresh configure downloads GoogleTest from GitHub; CMake caches it in the
  build directory afterward. CI runners need network access during configure.
- Android builds are unaffected except for sharing the same top-level CMake
  file.
