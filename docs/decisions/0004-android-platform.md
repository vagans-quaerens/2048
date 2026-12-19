# 0004 - Android Platform Base

- **Status:** Accepted
- **Date:** 2026-12-19
- **Builds on:** ADR 0003 (unified entry points)

## Context

The game has a shared game-rules layer, a small renderer, and desktop platform
backends for Linux (Wayland) and Windows (Win32). We want an Android platform
base that keeps the runtime small, readable, and direct against native APIs,
consistent with the project aim and ADR 0001. The desktop behavior, including
keyboard controls and layout, should remain unchanged.

Adding Android also requires a shared application layer: the application loop
and input mapping previously lived in `src/main.cpp` and need to be reused by a
non-desktop entry point. Android has additional platform concerns not present
on desktop: touch input, loading packaged assets, and surface/context loss when
the app goes to the background.

## Decision

### Shared application and platform layers

- Move the shared application loop into `src/app/app.cpp`,
  `vq::app::run_application(const vq::platform::PlatformContext&, int argc, char** argv)`.
  `src/main.cpp` keeps the thin desktop `main()` and Android `android_main()`
  adapters and passes platform-native launch data explicitly through
  `vq::platform::PlatformContext`.
- Put key mapping and touch swipe/tap recognition in `src/app/input.{hpp,cpp}`,
  covered by CTest input tests (`game2048_input_tests`).
- Expand the platform interface in `src/platform/platform.hpp`:
  - Event types: `Quit`, `KeyDown`, `KeyUp`, `Resize`, `TouchDown`, `TouchMove`,
    `TouchUp`, `TouchCancel`, `SurfaceCreated`, `SurfaceDestroyed`.
  - `Window`: `has_surface()`, `request_quit()`, `width()`/`height()` in
    surface pixels (0 without a surface), `swap_buffers()`, `poll_event`,
    `wait_events`, `now_seconds`.
  - `vq::platform::load_asset(context, name, error)` replaces direct filesystem
    font lookup; the renderer's `init` takes font bytes from platform assets.
  - `get_gl_proc` is desktop-only; Android links OpenGL ES 3 directly.
- Desktop `create_window` keeps its Wayland/EGL/OpenGL 3.3 core behavior and
  the Win32/WGL backend keeps its existing behavior; desktop `has_surface()` is
  always true.

### Rendering for both GL variants

- `src/render/gl.hpp` selects the GL header and shader prefix at compile time:
  `glad/gl.h` with `#version 330 core` on desktop, and `<GLES3/gl3.h>` with
  `#version 300 es\nprecision highp float;` when `GAME2048_GLES=1` (Android).
- `src/render/gl.cpp` provides `init_gl()` and `gl_info_string()`: GLAD loading
  on desktop, context validation on Android.
- Shaders and rendering are adapted for GLSL ES 3.00 while desktop placement
  and layout behavior stay unchanged. `Renderer::shutdown()` releases GL
  resources and must be called with the context current.

### Android backend and packaging

- Use NativeActivity + `android_native_app_glue` with pure C++ (no Java/Kotlin),
  EGL, and OpenGL ES 3.0.
- Gradle project under `android/`: AGP 8.13.1, Gradle wrapper 8.13, namespace
  and applicationId `org.vagansquaerens.game2048`, compileSdk/targetSdk 36,
  minSdk 24, ABIs `arm64-v8a` and `x86_64`, and `ndkVersion` pinned to
  `29.0.14206865`.
- Manifest: fixed portrait orientation, fullscreen theme, and
  `android.app.lib_name=game2048`. Repository `assets/` are packaged via
  Gradle.
- CMake builds a shared library `libgame2048.so` when `ANDROID` is set from
  `src/main.cpp`, `src/platform/platform_android.cpp`,
  `src/app/app.cpp`, `src/app/input.cpp`, `src/game/game.cpp`,
  `src/render/renderer.cpp`, `src/render/gl.cpp`, and `native_app_glue`, linking
  `android`, `log`, `EGL`, and `GLESv3` with `-uANativeActivity_onCreate`.
  Desktop builds keep their existing targets and add the input tests.
- Touch controls: single-finger swipe moves tiles; tap on the win/lose overlay
  continues/restarts; tap during play does nothing; the back key exits.
- Lifecycle: on `SurfaceDestroyed` (background), the app shuts down the
  renderer while the context is still current, then the platform tears down the
  EGL surface/context; game state stays in memory. On resume, `SurfaceCreated`
  creates a new surface/context and GL resources are reinitialized so the game
  resumes visually. No disk persistence.
- Local build/install: `cd android && ./gradlew assembleDebug` (Java 17,
  Android SDK/NDK, `ANDROID_HOME` or `local.properties`; NDK 29.0.14206865,
  CMake 3.22.1, platform 36), then
  `adb install -r android/app/build/outputs/apk/debug/app-debug.apk`.
- CI adds an Android job (Java 17, `android-actions/setup-android` with
  platform/build-tools/NDK/CMake) that runs
  `./gradlew --no-daemon assembleDebug` and uploads the
  `game2048-android-debug-apk` artifact alongside the Linux/Windows archives.
  Android CI produces a debug APK only; no signed release.

## Rationale and Consequences

- NativeActivity + `android_native_app_glue` avoids a Java/Kotlin wrapper and
  keeps the app pure C++ with a small footprint and direct NDK access. The
  tradeoff is losing Java convenience and GameActivity/AndroidX features.
- EGL + OpenGL ES 3.0 with a compile-time GL header/GLSL variant keeps the
  renderer on a portable subset without introducing a full cross-platform GL
  wrapper; desktop GLAD stays unchanged.
- The platform interface gains lifecycle events, touch input, asset loading,
  and a deferred context-teardown contract so `renderer.shutdown()` runs with a
  current context; desktop backends satisfy the same interface with
  `has_surface()` always true.
- Touch defaults (portrait, swipe/tap, no persistence, no animation or audio in
  this round) are chosen as a reviewable base rather than a final UX.
- Gradle/CMake packaging keeps the APK build declarative and lets CI produce a
  downloadable debug APK.
- Tradeoffs: Android needs a heavier CI job and local SDK/NDK setup; touch and
  lifecycle behavior still need device/emulator verification.
- Deferred future work: time-driven animation loop, audio, Web platform, and
  persistence.
- This is the initial reviewable Android base, expected to be split into
  focused pull requests after discussion.
