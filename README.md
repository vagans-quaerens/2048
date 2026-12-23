# 2048

A learning project for building the game runtime layer from scratch: window
creation, an OpenGL surface presented to the compositor, rendering, and keyboard
input. The rules are classic 2048: slide tiles, merge equal neighbors, reach 2048.

The platform layer is written directly against each operating system's APIs
instead of using SDL or another windowing library.

## Stack

- C++23 and CMake (>= 3.20)
- Linux: native Wayland (`xdg-shell`) + EGL + xkbcommon
- Windows: Win32 + WGL
- OpenGL 3.3 core, loaded with a bundled GLAD-generated loader
- Text rasterized with `stb_truetype` using the bundled Liberation Sans Bold font

## Build and Run (Linux)

Dependencies (Arch package names): `base-devel`, `cmake`, `pkgconf`,
`wayland`, `libxkbcommon`, `libglvnd`, `mesa`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/game2048
```

Run the tests:

```sh
ctest --test-dir build --output-on-failure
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

## Continuous Integration and Downloads

GitHub Actions builds and tests both platforms in Release mode on every push
to `main`, every pull request targeting `main`, and manual dispatches. Each
run uploads downloadable packages as workflow artifacts:

- `game2048-linux-x64.tar.gz`
- `game2048-windows-x64.zip`

Each package contains the executable, the `assets/` folder, `README.md`, and
`LICENSE`. Extract the archive and keep `assets/` next to the executable.
Artifacts are available from the run page under Actions and are kept for 30
days. See `docs/decisions/0002-ci-and-artifacts.md`.

## Controls

| Key | Action |
| --- | --- |
| Arrow keys or WASD | Move tiles |
| R | Restart the current game |
| Enter | Continue after reaching 2048 |
| Escape | Quit |

## Development Flags

- `--frames N` renders `N` frames and exits; useful as a smoke test.
- `--dump-frame PATH` writes the first rendered frame as a binary PPM image and
  exits after that frame; useful for visual checks under a running compositor.

## Repository Layout

- `src/game/` — pure, platform-independent game rules (`vq::game`).
- `src/platform/` — window, input, and OpenGL context backends
  (`platform_wayland.cpp`, `platform_win32.cpp`; namespace `vq::platform`).
- `src/render/` — OpenGL renderer, shaders, and text rendering (`vq::render`).
- `src/app/` — shared application loop (`vq::app::run_application`) and start
  option parsing (`vq::app::StartOptions`); namespace `vq::app`.
- `src/main.cpp` — platform entry adapters (`main` on desktop, `android_main`
  on Android once the Android backend is present).
- `tests/` — GoogleTest unit tests for game logic and start options.
- `third_party/` — vendored GLAD, `stb_truetype`, and generated `xdg-shell`
  protocol code; see `third_party/README.md`.
- `assets/` — bundled font and its license.
- `docs/` — design notes and decision records.

## Documentation

- `AGENTS.md` — working rules for this repository.
- `docs/design.md` — architecture and runtime overview.
- `docs/decisions/` — architecture and workflow decision records
  (`0001-tech-stack.md`, `0002-ci-and-artifacts.md`,
  `0003-unified-entry-points.md`, `0005-testing-with-googletest.md`,
  `0006-namespace-conventions.md`, `0007-cpp23.md`,
  `0008-expected-error-handling.md`).

## License

The project code is licensed under the MIT License; see `LICENSE`. Bundled
third-party code and assets keep their own licenses, documented in
`third_party/README.md` and `assets/`.
