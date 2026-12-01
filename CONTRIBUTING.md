# Contributing to Adaptive Cursor

Small, focused contributions are welcome. Read [AGENTS.md](AGENTS.md),
[docs/architecture.md](docs/architecture.md), and
[docs/configuration.md](docs/configuration.md) before changing rendering or
persisted configuration.

## Before opening a pull request

1. Explain the user-visible problem and the smallest proposed fix.
2. Preserve KWin cursor ownership, native fallback, hotspot, output transforms,
   premultiplied composition, and localized repaint behavior.
3. Do not renumber persisted enum values or broaden compatibility claims without
   a matching compatibility review.
4. Run `ctest --test-dir build --output-on-failure` after a clean build.
5. Do not include private logs, home-directory paths, build directories, RPMs,
   credentials, or screenshots containing personal information.

Rendering changes should include a focused regression test or a clear reason
why one is not practical. KWin API changes require testing against the exact
KWin revision named in [COMPATIBILITY.md](COMPATIBILITY.md).
