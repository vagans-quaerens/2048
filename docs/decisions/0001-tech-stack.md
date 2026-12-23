# 0001 - Tech Stack and Platform Layer

> Note: The C++ standard was later updated to C++23 by ADR 0007.

- **Status:** Accepted
- **Date:** 2026-12-17

## Context

2048 is the first game in this workspace and is also a learning project for
understanding the game runtime: creating a window, drawing with OpenGL,
presenting frames, and handling input. The collaborators use Linux (Arch with
the niri Wayland compositor) and Windows (MSVC). The rule is to avoid SDL
because it wraps the windowing system and would hide the layer we want to learn.

## Decision

- Use C++20 and CMake.
- Write a small platform layer directly against native APIs:
  - Linux: Wayland (`xdg-shell`) + EGL + `xkbcommon`.
  - Windows: Win32 + WGL.
- Use OpenGL 3.3 core with a vendored GLAD-generated loader.
- Render text with `stb_truetype` and a bundled open-source font
  (Liberation Sans Bold).
- Start with a playable, non-animated MVP and responsive layout based on the
  actual window size (required for tiling compositors such as niri).
- Keep game rules free of platform and rendering dependencies.

## Consequences

- The runtime remains small, readable, and educational.
- There are two platform backends to maintain; the Windows backend must be
  verified on an MSVC machine.
- Additional platform features (e.g. animations, audio) can be added later
  without changing the game rules layer.
- Build dependencies are limited to a C++20 compiler, CMake, and system
  Wayland/EGL/xkbcommon development packages on Linux.
