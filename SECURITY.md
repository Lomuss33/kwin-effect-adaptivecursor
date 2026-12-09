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
runtime directories, path-traversal segments (`..`), and live-style Wayland
socket names.

## Hardening & sharing invariants

- **Zero network / zero shell execution in runtime sources:** enforced by
  `tests/test_repo_hygiene.py` across `src/`.
- **CI supply-chain pinning:** workflows under `.github/workflows/` use
  explicit least-privilege `permissions:`, immutable 40-hex commit SHAs with
  `persist-credentials: false`, tag-format validation before release steps,
  and automated Dependabot checks (`.github/dependabot.yml`).
- **Unicode, CLI, and Qt input hardening:** profile names reject Unicode
  control, BiDi (`Other_Format`), zero-width, and Unicode Tag smuggling code
  points; CLI/INI error tokens and Qt stage labels/alerts force plain text; INI
  imports and watched config reads are size-bounded.
- **Repository hygiene:** `adaptivecursor-repo-hygiene` (CTest) verifies
  across tracked sources that no BiDi/Tag/ESC characters, secret/token patterns,
  or local home-directory paths are present.
- **ELF binary hardening:** `CMakeLists.txt` enables PIE (`-fPIE -pie` on
  `adaptivecursor-settings`), full RELRO (`-z relro -z now`), NX stacks
  (`-z noexecstack`), and `-fstack-protector-strong`, enforced by
  `packaging/check-staged.sh` and CI.
- **Release provenance attestations:** tagged multi-distro artifacts in
  `.github/workflows/release.yml` receive GitHub SLSA v1 build provenance
  attestations (`actions/attest-build-provenance`) verifiable with
  `gh attestation verify <package> --owner Lomuss33`.
