# 0002 - GitHub Actions CI and build artifacts

## Context

The repository has two platform backends: Linux (Wayland + EGL + xkbcommon)
and Windows (Win32 + WGL). Development machines are Linux only, so Windows
compilation needs a remote MSVC check. The repository is public, and builds
should be downloadable without requiring contributors or players to compile
locally. Changes are reviewed through pull requests.

## Decision

- Use GitHub Actions with standard GitHub-hosted runners on `ubuntu-latest`
  and `windows-latest`.
- Run the workflow on pushes to `main`, pull requests targeting `main`, and
  manual dispatches.
- Each run compiles both platforms in Release mode, runs the logic tests
  through CTest, and uploads packaged artifacts:
  - `game2048-linux-x64.tar.gz`
  - `game2048-windows-x64.zip`
- Each package contains the executable, `assets/`, `README.md`, and `LICENSE`.
- Upload artifacts as Actions artifacts only, kept for 30 days. Version tags
  and GitHub Releases are intentionally out of scope for now.
- Keep the workflow simple: official action major tags, `contents: read`
  permission, a 20-minute job timeout, and cancellation of superseded runs.

## Consequences

- Windows compilation and logic tests are verified on every push and pull
  request without a local MSVC machine.
- Downloads are discovered through the workflow run page and expire after 30
  days. Permanent releases can be added later if needed.
- Linux runtime smoke tests still require a Wayland compositor and GPU/GL
  driver, so CI covers compilation and logic tests only.
- Standard GitHub-hosted runners are free for public repositories. Hard
  platform limits still apply (6 hours per job, 35 days per workflow run).
