# Changelog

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
