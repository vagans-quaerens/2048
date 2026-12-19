# 2048 Design

## Overview

The game is split into four layers with one-directional dependencies:

```text
main.cpp
  -> app/        shared application loop, key mapping, touch gestures
  -> game/       pure rules and state
  -> platform/   window, input, GL context, assets
                 (Wayland/EGL, Win32/WGL, Android NativeActivity/EGL/GLES3)
  -> render/     OpenGL 3.3 core / OpenGL ES 3.0 renderer and text rasterization
```

`src/game/` has no dependency on the window system, OpenGL, or the renderer.
The application layer owns the shared loop, parses start options, and
translates input actions. The platform layer exposes an abstract `Window`
interface, logical keys/events, surface lifecycle, and asset loading. The
renderer consumes a `Game` snapshot and draws into the current OpenGL context,
receiving font bytes from platform assets. `src/main.cpp` contains only thin
platform entry adapters. `src/app/options.hpp` and `src/app/options.cpp`
define `vq::app::StartOptions` and its parser.

## Namespace Conventions

Namespaces mirror the source directories under the root namespace `vq`:
`vq::game`, `vq::platform`, `vq::app`, and `vq::render`. Types and functions
live in the namespace of their directory (for example `vq::game::Game` and
`vq::render::Renderer`). Entry points (`main`, `android_main`) stay in the
global namespace. See `docs/decisions/0006-namespace-conventions.md` for the
full rules on anonymous namespaces and using-declarations.

## Game Rules (`src/game/`)

- Board: 4x4 grid of integers (`0` means empty).
- Directions: up, down, left, right.
- A move compresses each row or column, merges equal adjacent tiles once from
  the movement edge (for example `[4, 4, 4, 4]` moving left becomes
  `[8, 8, 0, 0]` and gains 16 points), then spawns one new tile in an empty cell
  (90% chance of 2, 10% chance of 4).
- A move that changes nothing does not spawn a tile and does not add score.
- Reaching 2048 sets status to `Won`; `continue_after_win()` resumes play.
- When no empty cell or merge is possible, status becomes `Lost`.
- Randomness uses a small splitmix64 generator with an explicit seed, so tests
  can construct deterministic games.
- `reset()` starts a new game while keeping the best score; `reset(seed)` also
  clears the best score for deterministic tests.
- `from_grid()` is a test helper for constructing specific board states.

## Application Layer (`src/app/`)

- `vq::app::run_application(const vq::platform::PlatformContext& context, int argc,
  char** argv)` runs the shared loop. Desktop `src/main.cpp` passes its
  arguments; Android `android_main` passes `vq::platform::PlatformContext` carrying
  the non-owning `android_app*` and `(0, nullptr)`, which uses the default
  `vq::app::StartOptions`.
- `vq::app::StartOptions::parse(argc, argv)` in `src/app/options.{hpp,cpp}` parses
  desktop development flags (`--frames`, `--dump-frame`); defaults are
  `max_frames = 0` and an empty dump path.
- `action_for_key(vq::platform::Key)` maps logical keys to `InputAction`:
  arrows/WASD move, R restarts, Enter continues after a win, Escape quits.
- `TouchGesture` recognizes single-finger swipes and taps from touch events.
  The swipe/tap threshold is `max(24, min_dimension * 0.06)` pixels. Swipe
  direction follows the finger; a tap emits `Tap`.

## Platform Layer (`src/platform/`)

Common interface in `platform.hpp`:

- `PlatformContext`: platform-native launch data passed explicitly from the
  entry point. Currently it carries a non-owning `android_app*` on Android and
  is empty on desktop.
- `Key`: cross-platform logical keys used by the game.
- `Event`: `Quit`, `KeyDown`, `KeyUp`, `Resize`, `TouchDown`, `TouchMove`,
  `TouchUp`, `TouchCancel`, `SurfaceCreated`, `SurfaceDestroyed`. Touch
  positions are in surface pixels, matching `width()`/`height()`.
- `Window`: `poll_event`, `wait_events`, `has_surface`, `swap_buffers`,
  `width`/`height` (surface pixels, 0 when no surface), `now_seconds`, and
  `request_quit` (which causes a `Quit` event to be delivered).
- `create_window(config, context, error)`: creates the native window, graphics
  context, and input state using the explicit platform context. On Android it
  waits until the first surface is available.
- `get_gl_proc(name)`: desktop-only OpenGL function pointers for GLAD.
- `load_asset(context, name, error)`: loads a bundled asset (for example the
  font) into memory.
- `executable_dir()`: directory of the running executable, used by desktop
  backends to locate bundled assets.

### Linux backend (`platform_wayland.cpp`)

- Connects to the Wayland display, binds `wl_compositor`, `wl_seat`, and
  `xdg_wm_base`, and creates an `xdg_toplevel`.
- Handles `xdg_wm_base` pings, surface configure/ack, toplevel configure/close,
  and seat capabilities.
- Receives keyboard input through `wl_seat`/`wl_keyboard` and translates
  keysyms with `xkbcommon`.
- Creates an OpenGL 3.3 core context through EGL using the Wayland platform
  display and attaches it to the surface through `wl_egl_window`.
- A toplevel configure resizes the EGL window and emits a `Resize` event so the
  renderer redraws at the new size. This is required on tiling compositors such
  as niri.
- Event processing is event-driven; the main loop blocks in `wait_events` while
  idle and marks the view dirty only after input or resize events.
- `has_surface()` is always true until quit.

### Windows backend (`platform_win32.cpp`)

- Registers a window class and creates a standard Win32 top-level window.
- Creates a legacy WGL context to obtain `wglCreateContextAttribsARB`, then
  replaces it with an OpenGL 3.3 core context.
- Translates `WM_KEYDOWN`/`WM_KEYUP` (ignoring auto-repeat), `WM_SIZE`, and
  `WM_CLOSE` into the shared event structure.
- Resolves OpenGL entry points through `wglGetProcAddress` with fallback to
  `opengl32.dll`.
- `has_surface()` is always true until quit.
- Not yet compiled or verified on Windows; that verification must happen on an
  MSVC machine.

### Android backend (`platform_android.cpp`, `android/`)

- Pure C++ NativeActivity + `android_native_app_glue`, EGL + OpenGL ES 3.0,
  with no Java/Kotlin code.
- `src/main.cpp` defines `extern "C" android_main(android_app*)`, which
  stores the non-owning NativeActivity pointer in `vq::platform::PlatformContext` and
  calls `vq::app::run_application(context, 0, nullptr)`.
- Gradle project under `android/` (AGP 8.13.1, Gradle wrapper 8.13, namespace
  and applicationId `org.vagansquaerens.game2048`, compileSdk/targetSdk 36,
  minSdk 24, ABIs `arm64-v8a` and `x86_64`). The manifest sets fixed portrait
  orientation, a fullscreen theme, and `android.app.lib_name=game2048`; repo
  `assets/` are packaged by Gradle.
- CMake produces `libgame2048.so` on Android from
  `src/main.cpp`, `src/platform/platform_android.cpp`, shared
  `src/app/`, `src/game/`, and `src/render/` sources, `native_app_glue`,
  linking `android`, `log`, `EGL`, and `GLESv3` with
  `-uANativeActivity_onCreate`. Desktop targets are unchanged and add input
  tests (`tests/input_test.cpp`).
- Lifecycle: a single-finger swipe moves tiles; a tap on the win/lose overlay
  continues/restarts, and a tap during play does nothing; the back key quits.
- On `SurfaceDestroyed` (background), the application calls
  `renderer.shutdown()` while the GL context is still current; the platform then
  defers tearing down the EGL surface/context until after that shutdown. Game
  state stays in memory. On resume, `SurfaceCreated` creates a new surface and
  context, GL resources are reinitialized, and the game resumes visually. There
  is no disk persistence. `has_surface()` reports whether rendering is valid,
  and `width()`/`height()` are 0 without a surface.

## Renderer (`src/render/`)

- Desktop: OpenGL 3.3 core loaded through GLAD. Android: OpenGL ES 3.0 using
  system `<GLES3/gl3.h>`.
- `gl.hpp` selects the GL header and shader prefix at compile time:
  `glad/gl.h` + `#version 330 core` on desktop; `<GLES3/gl3.h>` +
  `#version 300 es\nprecision highp float;` with `-DGAME2048_GLES=1` on
  Android. `gl.cpp` implements `init_gl()` (GLAD loading on desktop, context
  validation on Android) and `gl_info_string()`.
- `Renderer::init(font_bytes, error)` takes font bytes loaded via
  `vq::platform::load_asset(context, name, error)`. Shaders and rendering are adapted for GLSL ES 3.00;
  desktop placement and layout behavior are unchanged.
- Rounded rectangles are drawn as a unit quad with a signed-distance-field
  fragment shader for anti-aliased corners.
- Text is rasterized once at startup with `stb_truetype` into a single-channel
  texture atlas containing printable ASCII glyphs. Each frame uploads a small
  dynamic vertex buffer of textured quads for the glyphs.
- Layout is computed from the actual surface size: margins, header, score
  boxes, square board, and cell padding all scale with the width/height. Text
  shrinks to fit where needed.
- Classic palette: warm background, beige board, slightly different tile colors
  by value, dark text for low tiles and light text for higher tiles.
- Overlays show `YOU WIN!` or `GAME OVER` with restart/continue hints.
- `Renderer::shutdown()` releases GL resources and must be called while the GL
  context is current.

## Application Loop (`src/app/app.cpp`)

1. `src/main.cpp` provides the platform entry adapters: desktop `main(argc,
   argv)` passes its arguments, and Android `android_main()` stores the
   non-owning NativeActivity pointer in `vq::platform::PlatformContext` and passes
   `(0, nullptr)`. Both call `vq::app::run_application(context, argc, argv)`.
2. Parse desktop development flags into `vq::app::StartOptions` (a dump request
   without an explicit frame count exits after one frame), create the window
   and graphics context using `vq::platform::PlatformContext`, initialize GL
   (`init_gl`), and report the GL version and renderer.
3. Load the bundled font through `vq::platform::load_asset(context, name, error)`
   and initialize the renderer with the bytes.
4. Create a game with a time-based seed.
5. Loop: render when dirty and a surface is available, present with
   `swap_buffers`, process input events (keyboard on desktop, touch and back key
   on Android), and block for events when nothing remains to draw. Handle
   surface lifecycle events and quit requests.
6. Map actions: move, restart, continue after win, quit.

Desktop development flags:

- `--frames N`: render at most N frames then exit (smoke test).
- `--dump-frame PATH`: read back the first rendered frame with `glReadPixels`
  and write a binary PPM (top-down rows), then exit after that frame. Used to
  verify rendering visually on the live Wayland session.

## Testing

- Unit tests use GoogleTest, fetched by CMake `FetchContent` at a pinned
  release and built only when `BUILD_TESTING` is enabled on desktop (Android
  builds do not fetch or compile tests). All test sources are linked into the
  single `game2048_tests` executable and registered with `gtest_discover_tests`,
  so every `TEST()` is a separate CTest case.
- `tests/game_test.cpp` (`GameTest`) covers spawning, merging rules (no double
  merges), directional moves, scoring and best score, blocking moves,
  win/continue flow, and loss detection.
- `tests/options_test.cpp` (`StartOptionsTest`) covers defaults, supported
  flags, missing values, unknown arguments, and `std::atoi`-style frame counts
  for `vq::app::StartOptions::parse`.
- `tests/input_test.cpp` (`InputTest`) covers key mapping and touch swipe/tap
  recognition (direction, threshold, active pointer, cancel/reset).
- Run with `ctest --test-dir build --output-on-failure` or directly via
  `./build/game2048_tests`; pass `--gtest_filter=...` to select cases.
- Window creation, rendering, and input can be smoke-tested on a live Wayland
  session with `--frames` and `--dump-frame`. Android is built with
  `(cd android && ./gradlew assembleDebug)` and installed from the repository
  root with `adb install -r android/app/build/outputs/apk/debug/app-debug.apk`;
  runtime verification needs a device or emulator.

## Known Limitations

- No animations, sound, or persistence across process restarts.
- Android has no disk persistence, animation, or audio in this base; game state
  is kept only in memory while backgrounded.
- Android CI produces an unsigned debug APK only; no signed release.
- Best score lives only in memory for the current process.
- Windows backend is implemented but unverified in this environment.
