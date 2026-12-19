# 0003 - Unified entry point file and explicit platform context

## Context

Desktop builds have a standard C++ `main(int argc, char** argv)` entry point.
Android NativeActivity applications built with `android_native_app_glue` instead
need an `extern "C"` `android_main(struct android_app*)` entry called on the
glue thread. Both entry points eventually start the same application loop.

Two separate entry files are valid, but they spread the entry adapters across
files. A global `android_app*` setter in the platform layer would hide the
dependency of window creation on the Android activity state, and the shared
entry should not take fake `argc`/`argv` values on Android. This change keeps
the existing application loop and desktop option parsing in place; it only
introduces the minimal cross-platform entry interface needed to combine the
two entry adapters.

## Decision

- Keep a single `src/main.cpp` with two thin, mutually exclusive entry adapters
  selected by `#if defined(__ANDROID__)`:
  - desktop: `main(argc, argv)` keeps the existing development-flag parsing
    and calls the shared loop helper;
  - Android: `extern "C" android_main(android_app*)` stores the non-owning
    NativeActivity pointer in `platform::PlatformContext` and calls the shared loop
    helper with default options.
- The existing application loop stays in `src/main.cpp` as a private
  `run_application(const platform::PlatformContext&, int max_frames,
  const std::string& dump_frame_path)` helper. No separate application
  module or option-parsing layer is introduced.
- Add `platform::PlatformContext` as the explicit carrier for platform-native
  launch state. For now it only carries the non-owning `android_app*` on
  Android, and it is passed to `platform::create_window(config, context, error)`.
- Conditional compilation in application code stays limited to the entry
  includes and entry adapters in `src/main.cpp`; platform-specific code stays
  in `src/platform/`.

## Consequences

- The diff is small and desktop behavior is unchanged, including existing
  command-line parsing behavior and tests.
- Window creation no longer needs a hidden global setter for Android state;
  follow-up Android work can consume `platform::PlatformContext` explicitly.
- The Android branch of `src/main.cpp` is compiled and exercised only once the
  Android platform backend and packaging are added in a follow-up change.
- If future platforms need more platform context data,
  `platform::PlatformContext` can be extended or an application module can be
  extracted when the need is proven.
