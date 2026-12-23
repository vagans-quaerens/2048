# Agent Guide - 2048

This repository is an independent game repository under the workspace `games/`
directory. The workspace guide still applies; this file adds project-specific
rules.

## Goal

Build 2048 as a learning project for the game runtime architecture: creating a
window, presenting an OpenGL surface, rendering game state, and handling keyboard
input. Keep the runtime small and understandable over feature-richness.

## Constraints

- Use C++23 and CMake (>= 3.20).
- Do **not** add SDL, GLFW, SFML, or another windowing/input abstraction. The
  platform layer must talk directly to Wayland/EGL/xkbcommon on Linux and to
  Win32/WGL on Windows.
- Keep the game rules in `src/game/` pure and independent of platform or
  rendering code so they can be unit tested without a window.
- Keep platform-specific code behind `src/platform/platform.hpp`; both backends
  must implement the same interface and stay in sync. Pass platform-native
  launch context explicitly via `vq::platform::PlatformContext`; avoid hidden global
  platform state.
- `src/app/` contains the shared application loop (`vq::app::run_application`) and
  start option parsing (`vq::app::StartOptions`).
  `src/main.cpp` contains the platform entry adapters (`main` on desktop,
  `android_main` on Android). Keep `#if defined(__ANDROID__)` limited to the
  entry includes/adapters.
- Follow the namespace mapping from ADR 0006: `src/game/` -> `vq::game`,
  `src/platform/` -> `vq::platform`, `src/app/` -> `vq::app`, and
  `src/render/` -> `vq::render`. Keep entry points (`main`, `android_main`) in
  the global namespace.
- Do not add third-party dependencies casually. Vendored code lives in
  `third_party/` with source and license information in
  `third_party/README.md`.
- Keep the layout responsive to the actual window size. The Linux test
  environment uses the niri tiling compositor, which resizes windows to tile
  them; do not assume a fixed 600x700 window.
- All code, comments, documentation, commit messages, and prompts must be in
  English.

## Code Conventions

- C++23, standard library preferred; avoid exceptions and RTTI in runtime code.
- Fallible APIs return `std::expected<T, std::string>` (or
  `std::expected<void, std::string>`) and are marked `[[nodiscard]]`. Return an
  error message with `std::unexpected(...)`; keep pure control-flow helpers as
  `bool`. Error messages are printed by the top-level application.
- `snake_case` for functions and methods, trailing underscore for private data
  members (for example `rng_`), `PascalCase` for types.
- Keep shaders and rendering details inside `src/render/`; expose a small
  renderer interface.
- Keep generated or vendored files unmodified.
- Use `namespace vq::<module> { ... }` in headers and sources. Put file-local
  helpers in an anonymous namespace in the `.cpp`; do not write
  `using namespace` in headers or at global scope (tests use explicit
  using-declarations inside their anonymous namespace).
- Unit tests use GoogleTest (fetched by CMake, test-only). Keep new test files
  listed explicitly in `CMakeLists.txt`; add `TEST()` cases inside the existing
  module test files when no new file is needed.

## Workflow

1. Read `docs/design.md` and relevant decision records before changing
   architecture.
2. Make focused changes and add GoogleTest cases for new behavior in
   `tests/game_test.cpp` for game rule changes and `tests/options_test.cpp` for
   start option parsing.
3. Verify on Linux with a clean build and tests:

   ```sh
   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
   cmake --build build -j
   ctest --test-dir build --output-on-failure
   ```

   If a Wayland session is available, smoke-test with
   `./build/game2048 --frames 2 --dump-frame /tmp/2048-frame.ppm`.
4. The Windows backend cannot be compiled in the Linux environment. If you
   touch `src/platform/platform_win32.cpp` or shared platform headers, state
   clearly that Windows compilation still needs verification on an MSVC machine.
5. Record significant architecture decisions under `docs/decisions/` and keep
   `docs/design.md` current.
6. Commit changes in this repository, not in the workspace repository. Never
   commit `build/` artifacts or local credentials.
