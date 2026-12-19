# Third-Party Code

All vendored code is kept unmodified unless noted; generated files come from
the upstream definitions committed alongside them.

| Directory | Component | Source | Notes / License |
| --- | --- | --- | --- |
| `glad/` | GLAD-generated OpenGL 3.3 core loader | Generated with glad2 2.0.8 from the Khronos `gl.xml` registry | No extensions; license headers retained in each generated file |
| `stb/` | `stb_truetype.h` v1.28 | https://github.com/nothings/stb | Public domain; header retained |
| `xdg-shell/` | `xdg-shell.xml` and generated protocol code | https://gitlab.freedesktop.org/wayland/wayland-protocols (`stable/xdg-shell/xdg-shell.xml`) | Generated with `wayland-scanner`; MIT license header retained in generated files |

The bundled font lives in `assets/` with its license file
(`assets/LiberationSans-LICENSE.txt`).

## Fetched Test Dependency

GoogleTest v1.18.0 is fetched by CMake `FetchContent` during desktop configure
and is not committed to the repository. Source:
https://github.com/google/googletest/archive/refs/tags/v1.18.0.tar.gz
(SHA-256 `6e3191c1455468b3fc35a417fb565c1c5071aee1b7e7f85e30cf48a98d37d8b5`).
GoogleTest is distributed under the BSD-3-Clause license; its license file is
included in the fetched source tree.
