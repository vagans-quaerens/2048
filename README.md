# 2048

A learning project for building the game runtime layer from scratch: window
creation, an OpenGL surface presented to the compositor, rendering, platform
input, and the game loop. The rules are classic 2048: slide tiles, merge equal
neighbors, reach 2048.

The platform layer is written directly against each operating system's APIs
instead of using SDL or another windowing library.

## Stack

- C++20 and CMake (>= 3.20)
- Shared application loop, key mapping, and touch gestures (`src/app/`)
- Linux: native Wayland (`xdg-shell`) + EGL + xkbcommon
- Windows: Win32 + WGL
- Android: NativeActivity + `android_native_app_glue` (pure C++, no Java/Kotlin)
  + EGL + OpenGL ES 3.0, packaged with Gradle
- Desktop: OpenGL 3.3 core, loaded with a bundled GLAD-generated loader
- Android: OpenGL ES 3.0 via system `<GLES3/gl3.h>`; shaders use GLSL ES 3.00
- Text rasterized with `stb_truetype` using the bundled Liberation Sans Bold font

## Build and Run (Linux)

Dependencies (Arch package names): `base-devel`, `cmake`, `pkgconf`,
`wayland`, `libxkbcommon`, `libglvnd`, `mesa`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/game2048
```

Run the tests (game rules, start options, and input gestures):

```sh
ctest --test-dir build --output-on-failure
./build/game2048_tests
```

The first configure downloads GoogleTest v1.18.0 into the build directory
(see `docs/decisions/0005-testing-with-googletest.md`).

## Build and Run (Windows)

Requirements: Visual Studio 2022 with the "Desktop development with C++"
workload, plus CMake.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
.\build\Release\game2048.exe
```

The build copies the `assets/` directory next to the executable automatically.

## Build and Run (Android)

The Android project lives under `android/` and packages the game as a debug APK
for arm64-v8a and x86_64, with minimum API 24 and target/compile SDK 36.

Requirements:

- Java 17
- Android SDK with platform 36 and matching build-tools, configured through
  `ANDROID_HOME` or `android/local.properties`
- Android NDK 29.0.14206865 (pinned as `ndkVersion` in
  `android/app/build.gradle.kts`)
- CMake 3.22.1 (via the Android SDK)

Build and install:

```sh
cd android
./gradlew assembleDebug
cd ..
adb install -r android/app/build/outputs/apk/debug/app-debug.apk
```

The APK is written to `android/app/build/outputs/apk/debug/app-debug.apk`.
Only a debug APK is produced for now; signed release builds are not set up.

## Continuous Integration and Downloads

GitHub Actions builds and tests Linux and Windows in Release mode on every push
to `main`, every pull request targeting `main`, and manual dispatches. It also
builds the Android debug APK. Each run uploads downloadable packages as
workflow artifacts:

- `game2048-linux-x64.tar.gz`
- `game2048-windows-x64.zip`
- `game2048-android-debug-apk` (the debug APK)

Each desktop package contains the executable, the `assets/` folder, `README.md`,
and `LICENSE`. Extract the archive and keep `assets/` next to the executable.
Artifacts are available from the run page under Actions and are kept for 30
days. See `docs/decisions/0002-ci-and-artifacts.md`.

## Controls

Desktop:

| Key | Action |
| --- | --- |
| Arrow keys or WASD | Move tiles |
| R | Restart the current game |
| Enter | Continue after reaching 2048 |
| Escape | Quit |

Android:

| Gesture | Action |
| --- | --- |
| Swipe | Move tiles (swipe direction follows the finger) |
| Tap on win/lose overlay | Continue or restart |
| Tap during play | Nothing |
| Back key | Quit |

## Development Flags

Desktop builds support:

- `--frames N` renders `N` frames and exits; useful as a smoke test.
- `--dump-frame PATH` writes the first rendered frame as a binary PPM image and
  exits after that frame; useful for visual checks under a running compositor.

## Repository Layout

- `src/game/` — pure, platform-independent game rules (`vq::game`).
- `src/app/` — shared application loop (`app.cpp`), start option parsing
  (`vq::app::StartOptions` in `options.{hpp,cpp}`), key mapping, and touch
  swipe/tap recognition (`input.{hpp,cpp}`; namespace `vq::app`).
- `src/platform/` — window, input, OpenGL/OpenGL ES context, and asset loading
  backends (`platform_wayland.cpp`, `platform_win32.cpp`, `platform_android.cpp`;
  namespace `vq::platform`).
- `src/render/` — OpenGL/OpenGL ES renderer, GL header selection (`gl.hpp`,
  `gl.cpp`), shaders, and text rendering (namespace `vq::render`).
- `src/main.cpp` — thin platform entry adapters (`main` on desktop,
  `android_main` on Android) calling `vq::app::run_application`.
- `android/` — Gradle project, manifest, and NativeActivity entry.
- `tests/` — GoogleTest unit tests for game logic, start options, and input
  gestures.
- `third_party/` — vendored GLAD, `stb_truetype`, and generated `xdg-shell`
  protocol code; see `third_party/README.md`.
- `assets/` — bundled font and its license.
- `docs/` — design notes and decision records.

## Documentation

- `AGENTS.md` — working rules for this repository.
- `docs/design.md` — architecture and runtime overview.
- `docs/decisions/0001-tech-stack.md` — rationale for the stack choices.
- `docs/decisions/0002-ci-and-artifacts.md` — CI jobs and downloadable
  artifacts.
- `docs/decisions/0003-unified-entry-points.md` — entry adapters and explicit
  platform context.
- `docs/decisions/0004-android-platform.md` — Android platform base decisions.
- `docs/decisions/0005-testing-with-googletest.md` — GoogleTest setup and test
  layout.
- `docs/decisions/0006-namespace-conventions.md` — `vq` namespace hierarchy and
  usage rules.

## License

The project code is licensed under the MIT License; see `LICENSE`. Bundled
third-party code and assets keep their own licenses, documented in
`third_party/README.md` and `assets/`.
