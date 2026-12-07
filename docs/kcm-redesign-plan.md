# Adaptive Cursor KCM Redesign Plan

## Goal

Make the KDE System Settings configuration module (`kwin_adaptivecursor_config`)
easy for a first-time user to understand and configure safely without adding a
daemon, tray icon, root helper, screen capture, input hook, or new rendering or
persisted KConfig ABI.

## Architecture and constraints

- **Single KDE interface:** enhance the existing Qt Widgets `KCModule` in
  `src/kcm/` hosted inside **System Settings → Workspace → Desktop Effects**.
- **Zero renderer changes:** `src/adaptivecursor.*`, `src/shaders/*`,
  `src/cursorgeometry.*`, and `src/cursorsourceresolver.*` remain untouched.
- **Preserved KConfig ABI:** keep all keys and enum indices in
  `src/adaptivecursorconfig.kcfg` unchanged (`Preset` 0–6 with `Custom = 4`,
  `GeometryMode` 0–1, `RenderMode` 0–4, `OutlineStyle` 0–7,
  `DecisionGranularity` 0–3).
- **Host dialog alignment:** let the Desktop Effects host dialog own `Apply`,
  `Reset`, `Defaults`, and plugin enablement (`adaptivecursorEnabled`), rather
  than duplicating Apply/Reset buttons or desyncing the Desktop Effects toggle.
- **Zero new build/RPM dependencies:** use existing Qt6 (`Core`, `Gui`,
  `Widgets`, `DBus`) and KF6 (`Config`, `ConfigWidgets`, `CoreAddons`, `I18n`,
  `KCMUtils`) components only.

## Phase 1 — KCM layout and presets

1. **Support warning banner:** query `org.kde.KWin /Effects` (`isEffectSupported`)
   via D-Bus and display an inline warning banner only when KWin explicitly
   reports `adaptivecursor` unsupported (for example, non-OpenGL compositing).
   Fail closed/silently when D-Bus or KWin is unreachable (e.g., offscreen tests).
2. **Quick preset cards:**
   - **Smart Contrast** — selects persisted `Preset = 6`.
   - **Compact Recommended** — applies the maintainer's compact effect profile
     (`Minimal`, `Exact RGB inversion`, `Local Adaptive B/W`, `2.00` logical px,
     `Regional`, radius `3.0`, hysteresis `0.02`, contrast `4.5`, strength `1.0`,
     softness `0.0`) and sets `Preset = Custom (4)` without adding a new enum.
   - **Exact Inversion** — selects persisted `Preset = 0` (`Windows Inverted`).
   - **Restore Native Cursor** — sets `RenderMode = 0` (Native cursor),
     `GeometryMode = 0`, `OutlineStyle = 4` (None), `OutlineWidth = 0.0`, and
     `Preset = Custom (4)` so applying cleanly releases cursor hiding.
3. **Five basic controls:**
   - `Preset` (`kcfg_Preset`, synced with the quick-action cards)
   - `Cursor shape` (`kcfg_GeometryMode`)
   - `Interior rendering` (`kcfg_RenderMode`)
   - `Perimeter style` (`kcfg_OutlineStyle`)
   - `Perimeter thickness` (synced 0.25-step slider + `kcfg_OutlineWidth` spinbox, `0–8` logical px)
4. **Collapsible Advanced settings (collapsed by default):**
   - `Decision granularity`, `Regional radius`, `Decision hysteresis`,
     `Minimum contrast`, `Inversion strength`, `Adaptive threshold`,
     `Adaptive softness`, `Transition softness`, and
     `Automatic complexity threshold`, each with concise tooltips.

## Phase 2 — Interactive offline preview

Redesign `AdaptiveCursorPreview` as an offline procedural illustration (no
screen capture):

- **Draggable cursor:** drag across the canvas with the mouse (`OpenHand` /
  `ClosedHand` feedback) to inspect live contrast behavior across transitions.
- **Selectable background samples:** Panorama (all zones at once), Dark
  (`#20242a`), `#808080`, Light (`#f5f5f5`), Gradient, Fine Checkerboard, Fine
  Dots, and Hard Split (Black/White).
- **Accurate local evaluation:** render against the actual background pixel
  neighborhood inside the preview `QImage`, so exact RGB inversion, `#808080 →
  #7F7F7F`, thickness changes, `Regional` / `Whole Cursor` / `Automatic`
  granularity, and `Local Adaptive B/W` perimeter splitting across light/dark
  boundaries update immediately.

## Phase 3 — Native KDE cursor theme and size link

Keep native KDE cursor theme and size visibly separate from effect settings:

- Add a dedicated **KDE Cursor Theme and Size** section with a
  **Configure KDE Cursor Theme & Size…** button launching
  `kcmshell6 kcm_cursortheme` (with `systemsettings kcm_cursortheme` fallback).
- Clarify that cursor theme (such as optional Bibata Original Ice) and size
  (such as `22 px`) are separate KDE input settings; Bibata is not bundled.

## Phase 4 — Validation and documentation

- Update `tests/test_preview.cpp` for the interactive draggable preview,
  sample selection, split-field local perimeter splitting, and drag positioning.
- Add automated KCM widget tests covering quick preset buttons, Compact
  Recommended, Restore Native Cursor, synced thickness slider/spinbox, and
  collapsed-by-default Advanced settings.
- Keep `tests/test_config_schema.py` passing with zero KConfig ABI regressions.
- Update `README.md` and `docs/configuration.md` to match the redesigned KCM.
- Build with CMake/Ninja and verify all CTest targets pass.
