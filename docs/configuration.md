# Configuration

The KConfig group is `[Effect-adaptivecursor]` in `~/.config/kwinrc`. The effect
is enabled separately with `[Plugins] adaptivecursorEnabled=true`.

## Persisted enums

- `Preset`: `0` Windows Inverted, `1` Maximum Contrast, `2` Adaptive —
  Recommended, `3` Minimal, `4` Custom, `5` Ultimate Adaptive, `6` Smart
  Contrast (preferred).
- `GeometryMode`: `0` Native semantic geometry, `1` Minimal canonical arrow.
- `RenderMode`: `0` Native, `1` exact encoded RGB inversion, `2` pure adaptive
  black/white, `3` minimum-contrast correction, `4` Hybrid inversion with
  binary fallback.
- `OutlineStyle`: `0` legacy Adaptive, `1` Black, `2` White, `3` Dual,
  `4` None, `5` Opposite interior polarity, `6` exact RGB complement,
  `7` Local Adaptive B/W.
- `DecisionGranularity`: `0` Per Pixel, `1` Regional, `2` Whole Cursor,
  `3` Intelligent Automatic.

Values are append-only for compatibility; do not renumber them.

## Numeric keys

| Key | Type and range | Meaning |
|---|---|---|
| `OutlineWidth` | Double, 0–8, 0.25 steps | Logical perimeter thickness |
| `MinimumContrast` | Double, 1–21 | Target used by correction/hybrid decisions |
| `InversionStrength` | Double, 0–1 | Blend from source to encoded complement |
| `AdaptiveThreshold` | Double, 0.10–0.90 | Linear-luminance black/white crossover |
| `AdaptiveSoftness` | Double, 0–0.40 | Legacy adaptive perimeter softness |
| `TransitionSoftness` | Double, 0–1 | Minimum-correction solver margin |
| `RegionalRadius` | Double, 1–24 logical px | Regional analysis neighborhood |
| `DecisionHysteresis` | Double, 0–0.10 | Linear-luminance Schmitt half-width |
| `AutomaticComplexityThreshold` | Double, 0.02–0.50 | Automatic range/edge classification threshold |

Exact inversion at strength 1 means encoded `#808080 → #7F7F7F`; it does not
replace a deficient complement with black or white. Binary modes select only
pure endpoints. Hybrid preserves the complement where it meets the target and
otherwise selects an endpoint. Smart Contrast combines exact inversion with
style 7; Regional grouping affects only the perimeter decision.

## Recommended Compact Configuration

This is a personal recommendation, not a changed package default:

- Shape: Minimal
- Interior: Exact RGB inversion
- Perimeter: Local Adaptive Black/White
- Thickness: 2 logical px
- Cursor size: 22 px
- Inversion strength: 100%
- Regional radius: 3 logical px
- Decision hysteresis: 0.02
- Native fallback theme: Bibata Original Ice

GUI: click **Compact Recommended** in the configuration page (which populates
the effect values above and selects **Custom** so no persisted enum changes),
or choose **Custom** and set the controls manually. In the interactive preview,
drag the cursor (or use the arrow keys; `Shift` for fine movement, `Space` to
re-center) to inspect live under-cursor colors and contrast ratios across
backgrounds. Click **Configure KDE Cursor Theme & Size…** to adjust the separate
KDE cursor theme and `22 px` size. The terminal configuration equivalent is:

```sh
kwriteconfig6 --file "$HOME/.config/kwinrc" --group Effect-adaptivecursor --key Preset 4
kwriteconfig6 --file "$HOME/.config/kwinrc" --group Effect-adaptivecursor --key GeometryMode 1
kwriteconfig6 --file "$HOME/.config/kwinrc" --group Effect-adaptivecursor --key RenderMode 1
kwriteconfig6 --file "$HOME/.config/kwinrc" --group Effect-adaptivecursor --key OutlineStyle 7
kwriteconfig6 --file "$HOME/.config/kwinrc" --group Effect-adaptivecursor --key OutlineWidth 2.0
kwriteconfig6 --file "$HOME/.config/kwinrc" --group Effect-adaptivecursor --key DecisionGranularity 1
kwriteconfig6 --file "$HOME/.config/kwinrc" --group Effect-adaptivecursor --key RegionalRadius 3.0
kwriteconfig6 --file "$HOME/.config/kwinrc" --group Effect-adaptivecursor --key DecisionHysteresis 0.02
kwriteconfig6 --file "$HOME/.config/kwinrc" --group Effect-adaptivecursor --key InversionStrength 1.0
kwriteconfig6 --file "$HOME/.config/kwinrc" --group Effect-adaptivecursor --key AdaptiveThreshold 0.18
kwriteconfig6 --file "$HOME/.config/kwinrc" --group Effect-adaptivecursor --key AdaptiveSoftness 0.0
kwriteconfig6 --file "$HOME/.config/kwinrc" --group Effect-adaptivecursor --key TransitionSoftness 0.0
kwriteconfig6 --file "$HOME/.config/kwinrc" --group Effect-adaptivecursor --key MinimumContrast 4.5
kwriteconfig6 --file "$HOME/.config/kwinrc" --group Effect-adaptivecursor --key AutomaticComplexityThreshold 0.18
busctl --user call org.kde.KWin /Effects org.kde.kwin.Effects reconfigureEffect s adaptivecursor
plasma-apply-cursortheme Bibata-Original-Ice --size 22
```

`plasma-apply-cursortheme` is KDE's session-aware notification/apply utility
for theme and size. It may report that a Plasma session restart is needed for
the newly applied cursor theme to display correctly. Do not change the live
configuration without user approval.

## Headless CLI, custom user profiles & INI snippets

`adaptivecursor-settings` supports headless CLI commands that do not open a
Qt GUI window and reconfigure KWin over D-Bus when a compositor session is active:

```sh
adaptivecursor-settings --toggle          # Toggle Native Pointer <-> last profile
adaptivecursor-settings --preset <name>   # Apply built-in alias or saved user profile
adaptivecursor-settings --status          # Print active [Effect-adaptivecursor] state
adaptivecursor-settings --list-presets    # List built-in aliases and saved profiles
```

Bind `adaptivecursor-settings --toggle` to a KDE Global Shortcut to pause or
resume the effect immediately during screencasts or games. Built-in aliases
include `smart` (`smart-contrast`), `compact` (`compact-bold`), `exact`
(`windows`), `native` (`off`), `adaptive` (`default`), `maximum`, `minimal`,
and `ultimate`.

Named user profiles (up to 12, max 40 characters) are persisted in
`~/.config/adaptivecursorrc` under `[UserProfiles]` and can be saved/deleted
from the Studio **Saved:** bar or selected with `--preset <name>`. Studio
also watches `~/.config/kwinrc` (`QFileSystemWatcher`) to stay synchronized with
external CLI/KCM changes when there are no unsaved edits, includes an **Import…**
dialog on the **System & Pipeline** page to apply pasted `[Effect-adaptivecursor]`
INI snippets. The interactive preview toolbar picks a background sample from a
menu, and its color swatches recolor the active sample (primary and, for
two-color samples, secondary), with **Invert** and **Reset** for the current
sample.

The Studio window adapts down to 360 × 480 logical pixels. Below 720 px wide
(or in a tall portrait window) the stage stacks above the controls, header
actions move to a full-width second row, form labels move above their fields,
and preset cards, segmented choices, and pipeline stages reflow into fewer
columns.
