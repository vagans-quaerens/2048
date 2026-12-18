# 0002 - GitHub Actions CI and downloadable builds

## Context

The repository has two platform backends: Linux (Wayland + EGL + xkbcommon)
and Windows (Win32 + WGL). Development machines are Linux only, so Windows
compilation needs a remote MSVC check. The repository is public, and players
should be able to download ready-to-run executables without building locally.

## Decision

- Use GitHub Actions with standard GitHub-hosted runners on `ubuntu-latest`
  and `windows-latest`.
- Every push to `main`, pull request, and manual run builds both platforms in
  Release mode, runs the logic tests through CTest, and uploads packaged
  artifacts:
  - `game2048-linux-x64.tar.gz`
  - `game2048-windows-x64.zip`
- Each package contains the executable, `assets/`, `README.md`, and `LICENSE`.
- Tag pushes matching `v*` additionally create a GitHub Release containing both
  packages.
- Artifacts are kept for 30 days; releases are kept permanently.

## Consequences

- Windows compilation and tests are verified on every change without a local
  MSVC machine.
- Linux runtime smoke tests still require a Wayland compositor and GPU/GL
  driver, so CI covers compilation and logic tests only.
- Standard GitHub-hosted runners are free for public repositories. Hard
  platform limits still apply (6 hours per job, 35 days per workflow run), and
  jobs use an explicit 20-minute timeout.
