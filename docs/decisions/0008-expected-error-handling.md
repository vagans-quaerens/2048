# 0008 - Use std::expected for Error Handling

- **Status:** Accepted
- **Date:** 2026-12-23

## Context

ADR 0007 adopts C++23. Before this change, fallible functions reported errors
with a mix of `bool`/nullptr/zero sentinels and a `std::string& error`
out-parameter. Runtime code avoids exceptions and RTTI. `std::expected` is part
of the C++23 standard library and makes the success value and error value part
of the function signature.

## Decision

- Fallible APIs return `std::expected<T, std::string>`, or
  `std::expected<void, std::string>` when there is no success value.
- Use `std::string` directly as the error type. Do not introduce a project-wide
  alias or shared error module; ADR 0006 requires declarations to live in their
  directory namespace, and an error type alias can be introduced later if a
  structured error representation is needed.
- Mark functions returning `std::expected` with `[[nodiscard]]`.
- Convert existing error-reporting APIs:
  - `create_window` returns `std::expected<std::unique_ptr<Window>, std::string>`;
  - platform backend `initialize` and `init_egl` helpers return
    `std::expected<void, std::string>`;
  - `Renderer::init` returns `std::expected<void, std::string>`;
  - shader `compile_shader` and `link_program` return
    `std::expected<GLuint, std::string>` instead of using zero as a failure
    sentinel;
  - `Impl::initialize` returns `std::expected<void, std::string>`.
- Return `{}` or the success value on success, and `std::unexpected(message)`
  on failure. Preserve existing error messages, cleanup order, and `std::cerr`
  output.
- Keep pure control-flow booleans (`poll_event`, `dump_frame`, render helpers)
  as `bool`.
- Do not change compiler flags or add `-fno-exceptions`/`-fno-rtti` at this
  time.

## Consequences

- Callers must explicitly handle or propagate failure; ignoring a fallible call
  produces a `[[nodiscard]]` warning.
- Error paths are expressed without exceptions, while error messages remain
  readable strings printed by the application entry point.
- Future fallible APIs (for example asset loading) follow the same signature
  convention.
