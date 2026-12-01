# Security policy

Adaptive Cursor is a local KWin effect. It does not run a root daemon, capture
screens through an external process, intercept input, or contact a service.

Please do not publish private compositor logs, home-directory paths, D-Bus
addresses, screenshots with personal information, or package-manager tokens in
an issue. Redact diagnostics first.

For a suspected security issue, use a private GitHub Security Advisory for this
repository after publication. If that is unavailable, contact the maintainer
through the GitHub account shown on the repository rather than opening a public
issue with exploit details.

The private fake-input client in `tools/` is test-only and refuses ordinary
runtime directories and live-style Wayland socket names.
