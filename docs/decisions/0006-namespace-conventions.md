# 0006 - Namespace conventions

## Context

The codebase originally mixed top-level namespaces (`platform`, `app`,
`render`, `game2048`) with a global `Renderer` class and a small `render::`
namespace. As the project grows, that inconsistency makes module ownership
unclear and risks collisions with common names such as `platform` or `app`.

## Decision

- Use one project root namespace, `vq` (short for Vagans Quaerens).
- Map source directories one-to-one to nested namespaces so the hierarchy is
  visible directly from the namespace name:
  - `src/game/` -> `vq::game` (for example `vq::game::Game`)
  - `src/platform/` -> `vq::platform` (for example `vq::platform::Window`)
  - `src/app/` -> `vq::app` (for example `vq::app::run_application`)
  - `src/render/` -> `vq::render` (for example `vq::render::Renderer`)
- Every public declaration in a header belongs to the namespace matching its
  directory. No project types or functions are added directly to `vq` or the
  global namespace.
- Keep entry points required by the platform ABI in the global namespace:
  desktop `main`, Android `extern "C" android_main`, and Android C glue
  callbacks. Forward declarations for platform C types (such as
  `struct android_app`) also stay global.
- Use C++17 nested namespace definitions (`namespace vq::game { ... }`) and a
  closing comment such as `} // namespace vq::game`.
- Put file-local helpers and types in an anonymous namespace inside the `.cpp`
  file; never declare them in headers.
- Do not use `using namespace` directives in headers or at global scope in
  source or test files. Tests may place explicit using-declarations such as
  `using vq::game::Game;` inside their anonymous namespace.
- Do not add additional `detail` or `internal` namespace levels until a real
  need appears.

## Consequences

- Namespace names mirror the directory tree, so ownership and dependencies are
  easier to see in code review.
- Moving a module to a different directory also means renaming its namespace.
- Existing code and tests are mechanically qualified to the new namespaces
  without behavioral changes; new code follows the same mapping from the start.
