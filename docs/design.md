# 2048 Design

## Overview

The game is split into layers with one-directional dependencies:

```text
main.cpp
  -> app/        shared application loop
  -> game/       pure rules and state
  -> platform/   window, input, OpenGL context (Wayland/EGL or Win32/WGL)
  -> render/     OpenGL 3.3 core renderer and text rasterization
```

`src/game/` has no dependency on the window system, OpenGL, or the renderer.
The platform layer exposes an abstract `Window` interface plus a small set of
logical keys and events. The renderer consumes a `Game` snapshot and draws into
the current OpenGL context. `src/main.cpp` contains the platform entry adapters,
and `src/app/app.cpp` contains the shared application loop. `src/app/options.hpp`
and `src/app/options.cpp` define `vq::app::StartOptions` and its parser.

## Namespace Conventions

Namespaces mirror the source directories under the root namespace `vq`:
`vq::game`, `vq::platform`, `vq::app`, and `vq::render`. Types and functions
live in the namespace of their directory (for example `vq::game::Game` and
`vq::render::Renderer`). Entry points (`main`, `android_main`) stay in the
global namespace. See `docs/decisions/0006-namespace-conventions.md` for the
full rules on anonymous namespaces and using-declarations.

## Error Handling

Fallible APIs return `std::expected<T, std::string>` (or
`std::expected<void, std::string>` when there is no success value) and are
marked `[[nodiscard]]`. Failure carries the error message directly via
`std::unexpected(...)`; the top-level application prints the message and exits.
Pure control-flow helpers that cannot fail with a message (`poll_event`,
`dump_frame`, etc.) stay `bool`. Exceptions and RTTI are avoided in runtime code
without changing compiler flags. See `docs/decisions/0008-expected-error-handling.md`.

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

## Platform Layer (`src/platform/`)

Common interface in `platform.hpp`:

- `PlatformContext`: platform-native launch data passed explicitly from the
  entry point. Currently it carries a non-owning `android_app*` on Android and
  is empty on desktop.
- `Key`: cross-platform logical keys used by the game.
- `Event`: quit, key down/up, or resize.
- `Window`: `poll_event`, `wait_events`, `swap_buffers`, width/height queries,
  and `now_seconds`.
- `create_window(config, context)`: creates the native window, OpenGL context,
  and input state using the explicit platform context. Returns
  `std::expected<std::unique_ptr<Window>, std::string>`.
- `get_gl_proc(name)`: returns OpenGL function pointers for GLAD.
- `executable_dir()`: directory of the running executable, used to locate
  bundled assets.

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

### Windows backend (`platform_win32.cpp`)

- Registers a window class and creates a standard Win32 top-level window.
- Creates a legacy WGL context to obtain `wglCreateContextAttribsARB`, then
  replaces it with an OpenGL 3.3 core context.
- Translates `WM_KEYDOWN`/`WM_KEYUP` (ignoring auto-repeat), `WM_SIZE`, and
  `WM_CLOSE` into the shared event structure.
- Resolves OpenGL entry points through `wglGetProcAddress` with fallback to
  `opengl32.dll`.
- Not yet compiled or verified on Windows; that verification must happen on an
  MSVC machine.

## Renderer (`src/render/`)

- `vq::render::Renderer` owns the OpenGL 3.3 core renderer; shader-based, no
  immediate mode.
- Rounded rectangles are drawn as a unit quad with a signed-distance-field
  fragment shader for anti-aliased corners.
- Text is rasterized once at startup with `stb_truetype` into a single-channel
  texture atlas containing printable ASCII glyphs. Each frame uploads a small
  dynamic vertex buffer of textured quads for the glyphs.
- Layout is computed from the actual framebuffer size: margins, header, score
  boxes, square board, and cell padding all scale with the window width/height.
  Text shrinks to fit where needed.
- Classic palette: warm background, beige board, slightly different tile colors
  by value, dark text for low tiles and light text for higher tiles.
- Overlays show `YOU WIN!` or `GAME OVER` with restart/continue hints.

## Entry Points and Application Loop (`src/main.cpp`, `src/app/`)

- `src/main.cpp` holds one thin adapter per platform entry ABI, selected with
  `#if defined(__ANDROID__)`:
  - desktop `main(argc, argv)` calls `vq::app::run_application(context, argc, argv)`
    with a default `vq::platform::PlatformContext`;
  - Android `extern "C" android_main(android_app*)` stores the non-owning
    NativeActivity pointer in `vq::platform::PlatformContext` and calls the same
    `vq::app::run_application` entry with `(0, nullptr)`, which uses the default
    options.
- `vq::app::run_application` is declared in `src/app/app.hpp` and defined in
  `src/app/app.cpp`. It obtains desktop development flags by calling
  `vq::app::StartOptions::parse(argc, argv)` from `src/app/options.hpp`.
- The Android branch is compiled and linked when the Android platform backend
  and packaging are added.

The application loop in `src/app/app.cpp`:

1. Parse desktop development flags into `vq::app::StartOptions`, create the window
   and OpenGL context using `vq::platform::PlatformContext`, load GLAD, report the
   GL version and renderer.
2. Initialize the renderer with the bundled font.
3. Create a game with a time-based seed.
4. Loop: render when dirty, present with `swap_buffers`, process input events,
   then block for events if nothing remains to draw.
5. Map keys: arrows/WASD move, R restarts, Enter continues after a win, Escape
   or window close quits.

Development flags:

- `--frames N`: render at most N frames then exit (smoke test).
- `--dump-frame PATH`: read back the first rendered frame with `glReadPixels`
  and write a binary PPM (top-down rows), then exit after that frame. Used to
  verify rendering visually on the live Wayland session.

## Testing

- Unit tests use GoogleTest, fetched by CMake `FetchContent` at a pinned
  release and built only when `BUILD_TESTING` is enabled on desktop. All test
  sources are linked into the single `game2048_tests` executable and registered
  with `gtest_discover_tests`, so every `TEST()` is a separate CTest case.
- `tests/game_test.cpp` (`GameTest`) covers spawning, merging rules (no double
  merges), directional moves, scoring and best score, blocking moves,
  win/continue flow, and loss detection.
- `tests/options_test.cpp` (`StartOptionsTest`) covers defaults, supported
  flags, missing values, unknown arguments, and `std::atoi`-style frame counts
  for `vq::app::StartOptions::parse`.
- Run with `ctest --test-dir build --output-on-failure` or directly via
  `./build/game2048_tests`; pass `--gtest_filter=...` to select cases.
- Window creation, rendering, and input can be smoke-tested on a live Wayland
  session with `--frames` and `--dump-frame`.

## Known Limitations

- No animations, sound, or persistence across process restarts.
- Best score lives only in memory for the current process.
- Windows backend is implemented but unverified in this environment.
