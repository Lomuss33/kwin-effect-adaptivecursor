# Changelog

## [Unreleased]

## [0.2.8] - 2026-12-13

- Added a new four-surface application logo (shared by the app, KCM, README,
  and demo site) and an interactive browser demo published on GitHub Pages
  (`site/`).
- Pointed the AppStream screenshots at the current Studio renders.

- Refreshed `KConfigSkeleton` state (`cfg->read()`) before `SettingsWindow`
  and KCM saves so manual Apply/Save overwrites stale external `[Effect-adaptivecursor]`
  edits on disk without clobbering unrelated config groups.
- Seeded initial cursor metrics on `AdaptiveCursorEffect` construction and cold
  moves/reconfigures so the first localized repaint uses accurate cursor dimensions.
- Synced `src/metadata.json` (`0.2.7`) with `CMakeLists.txt` and guarded against
  future drift in `tests/test_config_schema.py`.
- Fixed per-tile `outline_width` override in `tools/generate_showcase.py`,
  regenerated `assets/adaptive-cursor-thickness.svg`, eliminated PySide6
  `screenChanged` disconnect warnings and per-frame stripe pixmap allocation in
  `tools/wayland_test_canvas.py`, and aligned `tools/render_reference.py` with
  the v0.2.3+ Minimum Contrast bisection and strict Hybrid math.
- Hardened empty-path failure checks under `set -e` in `tests/nested-smoke.sh`
  and `.github/workflows/release.yml`, updated `[ToggleBackup]` when switching to
  Native Pointer from Studio, and aligned Fine Tuning widget enablement with the
  active shader analysis paths.
- Hardened sharing and supply-chain security without changing compositor hot
  paths: pinned all GitHub Actions to Node 24 immutable 40-hex commit SHAs with
  least-privilege permissions and Dependabot monitoring, rejected BiDi/Unicode
  Tag smuggling and ANSI escapes in user profile/INI/CLI handling, enforced
  `Qt::PlainText` on Studio labels/alerts and bounded file reads, added `..`
  path-traversal rejection in `private_fake_input.c`, and added the
  `adaptivecursor-repo-hygiene` CTest.
- Enabled modern ELF binary hardening in `CMakeLists.txt` (PIE, full RELRO
  `-z relro -z now`, NX stack, `-fstack-protector-strong`) and enforced it in
  `packaging/check-staged.sh` and Fedora CI, added GitHub SLSA build provenance
  attestations (`actions/attest-build-provenance`) to `release.yml`, added
  CI PR concurrency cancellation, and hardened `IntegralRgb::boxMean()`,
  `ensureKwinrcWatched()`, and `tools/physical_mode_sequence.sh`.
- Redesigned the Studio app layout as flat, full-bleed panels with sharp 90°
  corners: the stage, its toolbar, the pixel loupe/contrast scope dock, tabs,
  section bars, preset cards, and button groups run edge to edge, and adjacent
  buttons join into hairline-separated strips. Combo and spin-box arrows use
  bundled flat chevron icons instead of the base style's boxed arrows.
- Reworked the interactive preview toolbar (Studio and KCM): a sample menu with
  thumbnails replaces the row of sample buttons, each sample keeps its own
  editable primary/secondary colors with **Invert** and **Reset**, and the
  **All** panorama adds a saturated color row (cobalt, crimson, spectrum, hue
  split, chroma, dots, emerald) under the grayscale row. The canvas now runs
  full-bleed and the Studio hides the redundant inspector strip.
- Made the Studio window responsive down to 360 × 480 (was 740 × 520): the
  stage stacks above the controls in narrow or portrait windows, the header
  actions move to a second row, forms wrap labels above fields, grids reflow to
  fewer columns, the system buttons stack vertically, and long values elide.
- Fixed Studio theme switching so Light/Studio/System repaint every surface:
  themes now apply through the application palette, explicit per-widget
  palettes are cleared, and derived band colors follow the new theme.
- Gave the Studio a consistent color language on its neutral black/white
  surfaces: action buttons are blue-tinted, primary actions and toggles that
  are on (Live) are solid blue, and chosen options (cursor shape,
  granularity, thickness chips, quick profile cards, combo lists) are purple.
  Studio and Light now use a true blue accent (`#2f6fed` / `#2563eb`) with
  white text, and tinted button text is kept at WCAG AA contrast under any
  system palette.
- Replaced the filled accent block beside **Live Interactive Stage** with a
  quiet `Preset: …` / `Profile: …` note so it reads as status, not a button.
- Re-clicking the active thickness chip, cursor shape, or granularity option
  no longer demotes a named preset to **Custom**, and re-picking the preview
  sample shown in the menu now leaves the custom color sample.
- The Studio header re-evaluates its one-row/two-row layout when the KWin
  status pill or **Enable Effect** button changes.

## [0.2.7] - 2026-12-08

- Added headless CLI quick controls (`--toggle`, `--preset <name>`, `--status`,
  `--list-presets`) in `adaptivecursor-settings` for KDE Global Shortcuts and
  scripts without starting a GUI session.
- Added named custom user profiles (`~/.config/adaptivecursorrc`, up to 12)
  with **Save…** / **Delete** controls in Studio and `--preset <name>` lookup.
- Added `[Effect-adaptivecursor]` INI snippet **Import…** dialog in Studio,
  live `QFileSystemWatcher` `kwinrc` auto-sync, and a Custom **Hex / …**
  background color swatch picker in `AdaptiveCursorPreview`.
- Added KDE/Qt translation extraction (`Messages.sh`,
  `po/kwin_effect_adaptivecursor.pot`, `ki18n_install(po)`), Arch `aarch64`
  `PKGBUILD` support, `tools/measure_nested.sh` isolated compositor measurements,
  and automated multi-distro release packaging (`.github/workflows/release.yml`).
- Hardened KWin `paintScreen()` fail-closed cursor visibility release and
  `reconfigure()` outline-shrink repaint padding, eliminated blocking KCM
  `QDBusInterface` introspection, synchronized preview Hybrid/Regional and
  Minimum Contrast math with `adaptivecursor.frag`, and added config reparse
  guards in `SettingsWindow` and the KCM.

## [0.2.6] - 2026-12-08

- Introduced the standalone **Adaptive Cursor Studio** desktop application
  (`adaptivecursor-settings`) with a two-column live stage, 6× hotspot pixel
  loupe, log-scale WCAG contrast transfer scope, visual `ProfileCard` tiles,
  segmented Fine Tuning / System & Pipeline pages, debounced Live Apply, and a
  3-way theme switcher.
- Added `.copr/Makefile` for Fedora COPR builds and multi-distro CI and
  packaging definitions for openSUSE Tumbleweed OBS, Arch AUR, Debian Testing,
  and NixOS (`flake.nix`).

## [0.2.5] - 2026-12-07

- Added a standalone KDE Application Menu / KRunner launcher
  (`org.kde.adaptivecursor.desktop`), split-cursor SVG app icon, and AppStream
  MetaInfo (`org.kde.adaptivecursor.metainfo.xml`).
- Pinned KCM storage explicitly to `kwinrc` and added a conditional **Enable
  Effect** banner when KWin has `adaptivecursor` unloaded.
- Added a live under-cursor color and WCAG contrast inspector with
  edge-protection readout, keyboard arrow/sample-cycling shortcuts, and cached
  background rendering in the interactive preview.
- Arranged quick preset buttons in a responsive `2×2` grid, wrapped the KCM
  form in a scroll-safe container, and fixed a `KConfigDialogManager` hash-order
  race during **Load** / **Defaults**.
- Added `Messages.sh`, `libdrm-devel` dependency in the RPM spec and CI, and an
  unverified 6.8.x CI compile-check option.

## [0.2.4] - 2026-12-07

- Redesigned the KDE System Settings configuration module
  (`kwin_adaptivecursor_config`) with quick preset buttons (**Smart Contrast**,
  **Compact Recommended**, **Exact Inversion**, and **Restore Native Cursor**).
- Focused the main view on five core controls (**Preset**, **Cursor shape**,
  **Interior rendering**, **Perimeter style**, and a synced 0.25-step slider +
  spinbox for **Perimeter thickness**), moving secondary tuning parameters
  under a collapsed-by-default **Advanced settings** section.
- Replaced the static preview tiles with an interactive offline preview
  featuring a draggable cursor, selectable background samples (All, Dark,
  `#808080`, Light, Gradient, Checker, Dots, and Split B/W), and live local
  perimeter splitting.
- Added a separate **Configure KDE Cursor Theme & Size…** launcher and a
  conditional KWin OpenGL support warning banner while keeping the KConfig ABI
  and rendering pipeline unchanged.
- Added automated KCM widget coverage (`adaptivecursor-kcm`) and updated
  preview and schema tests.

## [0.2.3] - 2026-12-01

- Added Smart Contrast: exact encoded RGB inversion with a locally adaptive,
  crisp black/white perimeter.
- Added Minimal canonical-arrow geometry with conservative native fallback.
- Added Regional decision grouping and Schmitt hysteresis for stable local
  perimeter decisions.
- Preserved fractional 0–8 logical-pixel perimeter thickness and the existing
  rendering-mode ABI.
- Validated the Fedora 45 / KWin 6.8.3-2.fc45 build, package, and private
  nested GPU path.

## [0.2.2] - 2026-12-01

- Added GPU-resident local/global analysis, configurable decision granularity,
  fractional perimeter width, and Ultimate Adaptive.

## [0.2.1] - 2026-11-29

- Corrected output transforms, cursor UVs, premultiplied composition, local
  repainting, contrast handling, and native-cursor recovery.

## [0.2.0] - 2026-11-29

- Added selectable rendering modes, presets, configuration UI, and initial
  minimum-contrast behavior.
