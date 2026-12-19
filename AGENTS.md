# Agent Guide - 2048

This repository is an independent game repository under the workspace `games/`
directory. The workspace guide still applies; this file adds project-specific
rules.

## Goal

Build 2048 as a learning project for the game runtime architecture: creating a
window, presenting an OpenGL/OpenGL ES surface, rendering game state, and
handling keyboard and touch input. Keep the runtime small and understandable
over feature-richness.

## Constraints

- Use C++20 and CMake (>= 3.20).
- Do **not** add SDL, GLFW, SFML, or another windowing/input abstraction. The
  platform layer must talk directly to native APIs: Wayland/EGL/xkbcommon on
  Linux, Win32/WGL on Windows, and NativeActivity/`android_native_app_glue`/EGL/
  OpenGL ES 3.0 on Android (no Java/Kotlin wrapper).
- Keep the game rules in `src/game/` pure and independent of platform or
  rendering code so they can be unit tested without a window.
- Keep application logic and input mapping shared in `src/app/`; platform
  backends only translate native events and provide windowing/graphics/asset
  services.
- Keep platform-specific code behind `src/platform/platform.hpp`; all backends
  must implement the same interface and stay in sync. Pass platform-native
  launch context explicitly via `vq::platform::PlatformContext`; avoid hidden global
  platform state.
- Rendering must work with both desktop OpenGL 3.3 core and OpenGL ES 3.0
  through the compile-time selection in `src/render/gl.hpp`; keep shaders valid
  GLSL ES 3.00.
- Respect the deferred context teardown contract: `renderer.shutdown()` is
  called while the GL context is current, before the platform destroys the EGL
  surface/context on `SurfaceDestroyed`.
- Rendering must work with both desktop OpenGL 3.3 core and OpenGL ES 3.0
  through the compile-time selection in `src/render/gl.hpp`; keep shaders valid
  GLSL ES 3.00.
- Respect the deferred context teardown contract: `renderer.shutdown()` is
  called while the GL context is current, before the platform destroys the EGL
  surface/context on `SurfaceDestroyed`.
- `src/app/` contains the shared application loop (`vq::app::run_application`),
  start option parsing (`vq::app::StartOptions`), key mapping, and touch gesture
  handling. `src/main.cpp` contains the platform entry adapters (`main` on
  desktop, `android_main` on Android) and no shared application logic; keep
  `#if defined(__ANDROID__)` limited to the entry includes/adapters.
- Follow the namespace mapping from ADR 0006: `src/game/` -> `vq::game`,
  `src/platform/` -> `vq::platform`, `src/app/` -> `vq::app`, and
  `src/render/` -> `vq::render`. Keep entry points (`main`, `android_main`) in
  the global namespace.
- Do not add third-party dependencies casually. Vendored code lives in
  `third_party/` with source and license information in
  `third_party/README.md`. On Android, the GL header comes from the NDK/NDK
  system GLES3 headers rather than a vendored loader.
- Keep the layout responsive to the actual surface size. The Linux test
  environment uses the niri tiling compositor, which resizes windows to tile
  them; do not assume a fixed 600x700 window.
- All code, comments, documentation, commit messages, and prompts must be in
  English.

## Code Conventions

- C++20, standard library preferred; avoid exceptions and RTTI in runtime code.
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
   `tests/game_test.cpp` for game rules, `tests/options_test.cpp` for start
   option parsing, and `tests/input_test.cpp` for key mapping and touch gestures.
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
5. If an Android SDK/NDK environment is available, build the debug APK with
   `cd android && ./gradlew assembleDebug` and install with `adb install -r`.
   Otherwise, state clearly that Android compilation still needs verification;
   do not assume Android changes were compiled.
6. Record significant architecture decisions under `docs/decisions/` and keep
   `docs/design.md` current.
7. Commit changes in this repository, not in the workspace repository. Never
   commit `build/` artifacts, Gradle outputs, or local credentials (for example
   `android/local.properties`).
