# 0002 - GitHub Actions CI and build artifacts

## Context

The repository now has three platform targets: Linux (Wayland + EGL +
xkbcommon), Windows (Win32 + WGL), and Android (NativeActivity + EGL +
OpenGL ES 3.0). Development machines are Linux only, so Windows compilation
needs a remote MSVC check and Android compilation needs a self-contained SDK/NDK
environment. The repository is public, and builds should be downloadable
without requiring contributors or players to compile locally. Changes are
reviewed through pull requests.

## Decision

- Use GitHub Actions with standard GitHub-hosted runners: `ubuntu-latest` for
  Linux, `windows-latest` for Windows, and `ubuntu-latest` for Android.
- Run the workflow on pushes to `main`, pull requests targeting `main`, and
  manual dispatches.
- The Linux and Windows jobs compile in Release mode, run all tests through
  CTest, and upload packaged artifacts:
  - `game2048-linux-x64.tar.gz`
  - `game2048-windows-x64.zip`
- Each desktop package contains the executable, `assets/`, `README.md`, and
  `LICENSE`.
- The Android job sets up Java 17 with `actions/setup-java` and installs the
  Android SDK, build-tools, NDK, and CMake with `android-actions/setup-android`
  (platform 36, build-tools 36.0.0, NDK 29.0.14206865, CMake 3.22.1), sets up
  Gradle with `gradle/actions/setup-gradle`, and builds the debug APK with:

  ```sh
  (cd android && ./gradlew --no-daemon assembleDebug)
  ```

  and uploads `android/app/build/outputs/apk/debug/app-debug.apk` as the
  `game2048-android-debug-apk` artifact, kept for 30 days.
- Android CI builds a debug APK only; signed release APKs and publishing are
  out of scope for now.
- Upload artifacts as Actions artifacts only, kept for 30 days. Version tags
  and GitHub Releases are intentionally out of scope for now.
- Keep the workflow simple: official action major tags, `contents: read`
  permission, a 20-minute timeout for the Linux and Windows jobs (30 minutes
  for the heavier Android job), and cancellation of superseded runs.

## Consequences

- Windows compilation and logic tests are verified on every push and pull
  request without a local MSVC machine.
- Android compilation is verified on every push and pull request without a
  local Android SDK/NDK setup, and a debug APK is downloadable from each run.
- Downloads are discovered through the workflow run page and expire after 30
  days. Permanent releases can be added later if needed.
- Linux and Android runtime smoke tests still require a display/compositor and
  GPU/GL driver (a physical device or emulator for Android), so CI covers
  compilation and tests only; the debug APK is unsigned for release purposes.
- Standard GitHub-hosted runners are free for public repositories. Hard
  platform limits still apply (6 hours per job, 35 days per workflow run).
  Android jobs are heavier than desktop builds because of the SDK/NDK setup.
