# Adaptive Cursor — Inverted Mouse Pointer for KDE Plasma and Wayland

[![build-and-test](https://github.com/Lomuss33/kwin-effect-adaptivecursor/actions/workflows/ci.yml/badge.svg)](https://github.com/Lomuss33/kwin-effect-adaptivecursor/actions/workflows/ci.yml)

Adaptive Cursor is an open-source native KWin effect that dynamically inverts
the desktop colors underneath the mouse pointer. It combines Windows-style RGB
inversion with configurable high-contrast black-and-white perimeter rendering,
customizable cursor geometry, and native KDE integration.

It is different from a static XCursor theme: the cursor samples the already
composited pixels below it, so the interior can invert arbitrary application
content while the perimeter remains independently configurable.

> **Verified release:** v0.2.7 is verified on Fedora 45 x86_64 with KWin
> 6.8.3-2.fc45. Do not assume compatibility with another KWin revision or
> distribution. See [COMPATIBILITY.md](COMPATIBILITY.md).

## Visual showcase

The following are deterministic **illustrations**, generated from the Minimal
arrow geometry in `src/cursorgeometry.cpp` and the Smart Contrast rules in
`src/shaders/adaptivecursor.frag`. Each equal-sized tile contains exactly one
centered cursor. The cursor is enlarged proportionally from the recommended
22 px size, with a 2 logical px perimeter.

![Adaptive Cursor illustration grid: exact RGB inversion and local black/white perimeter across black, white, gray, primary and secondary colors, gradients, checkerboards, fine dots, split light/dark fields, and interface-like backgrounds](assets/adaptive-cursor-showcase.svg)

*Illustration only—not a compositor screenshot. Solid tiles show exact encoded
RGB complements; patterned tiles show the same complement and local binary
perimeter decision over each field.*

### Perimeter thickness

![Adaptive Cursor perimeter thickness illustration showing the same centered cursor at zero, one, two, and four logical pixels](assets/adaptive-cursor-thickness.svg)

*Illustration order: 0, 1, 2, and 4 logical px. The perimeter remains
independent from the exact inverted interior.*

### Rendering modes

![Adaptive Cursor rendering-mode illustration comparing native, exact inversion, adaptive black and white, minimum contrast, Hybrid, and Smart Contrast](assets/adaptive-cursor-modes.svg)

*Illustration order: Native baseline, Windows inversion, Adaptive B/W, Minimum
Contrast, Hybrid, and Smart Contrast. These assets are generated SVGs, not
captured desktop output.*

Regenerate every visual reproducibly with the Python standard-library script:

```sh
python3 tools/generate_showcase.py --output-dir assets
```

A compositor-visible moving-cursor GIF is intentionally not fabricated: common
recording paths may omit or separately render a software cursor. A real
workstation recording can be added later with a trusted capture path.

### Adaptive Cursor Studio app & System Settings control center

![Adaptive Cursor Studio standalone desktop app on KDE Plasma 6 Wayland showing the Live Interactive Stage, 6x Tip Loupe, real-time WCAG Contrast Scope, custom-painted ProfileCards, and live appearance controls](assets/studio-app.png)

*Real KDE Plasma 6 Wayland window capture of the standalone `adaptivecursor-settings` v0.2.6 Studio Dark interface with Live Apply, 6× hotspot pixel loupe, and WCAG contrast transfer scope.*

![Adaptive Cursor configuration module inside KDE System Settings Desktop Effects showing quick presets, the interactive draggable preview, five primary controls, the separate KDE cursor theme button, and collapsed Advanced settings](assets/kcm-control-center.png)

*Real KDE Plasma 6 System Settings screenshot of the integrated KCM module (`kwin_adaptivecursor_config`) on Fedora 45.*

## Features

- Exact encoded RGB inversion, including `#808080 → #7F7F7F` at full strength.
- Pure black/white adaptive, minimum-contrast, and Hybrid rendering modes.
- Smart Contrast: exact inverted interior plus locally adaptive black/white
  perimeter that can intentionally split across the cursor.
- Independent perimeter styles and 0–8 logical-pixel thickness in 0.25-pixel
  increments.
- Native semantic cursor behavior, logical hotspots, fractional scaling, and
  conservative Minimal canonical-arrow geometry.
- GPU-resident local analysis, Regional grouping, Schmitt hysteresis, localized
  repainting, and fail-closed native-cursor recovery.
- Standalone **Adaptive Cursor Studio** desktop app (`adaptivecursor-settings`) with live KWin sync (`Live Apply` + automatic `kwinrc` watcher), custom named profiles, `[Effect-adaptivecursor]` INI snippet import/export, interactive stage with custom hex background color picker, `6×` hotspot pixel loupe, live log-scale WCAG contrast transfer curve, GPU pipeline inspector, and the embedded KDE System Settings KCM (`kwin_adaptivecursor_config`) — no daemon, input hook, root helper, external screen capture, or custom KWin fork.
- Headless CLI controls (`adaptivecursor-settings --toggle`, `--preset <name>`, `--status`, `--list-presets`) suitable for KDE Global Shortcuts and scripts without starting a GUI session, plus extraction-ready translation support (`Messages.sh`, `po/kwin_effect_adaptivecursor.pot`).

## Quick installation

For the verified Fedora RPM, first confirm the exact KWin ABI:

```sh
rpm -q kwin kwin-common kwin-libs kwin-devel
rpm -K --nosignature kwin-effect-adaptivecursor-0.2.7-1.fc45.x86_64.rpm
sha256sum -c SHA256SUMS
sudo dnf upgrade ./kwin-effect-adaptivecursor-0.2.7-1.fc45.x86_64.rpm
```

Automated **Fedora COPR** SRPM packaging is configured via [`.copr/Makefile`](.copr/Makefile) (`make_srpm` method) with `packaging/kwin-effect-adaptivecursor.spec`, and tagged releases also publish `x86_64`/`amd64` multi-distro artifacts (openSUSE Tumbleweed RPM, Debian Testing `.deb`, Arch Linux `pkg.tar.zst`, Fedora COPR SRPM, and `SHA256SUMS-multidistro`) via [`.github/workflows/release.yml`](.github/workflows/release.yml). Multi-distro packaging manifests for **openSUSE OBS**, **Arch AUR** (`PKGBUILD` declares `x86_64` & `aarch64`), **Debian / KDE Neon**, and **NixOS**, plus **KDE Store (`store.kde.org`)** listing instructions, live in [`docs/PACKAGING.md`](docs/PACKAGING.md) and [`INSTALL.md`](INSTALL.md).

Then open **Adaptive Cursor** directly from the KDE Application Launcher /
KRunner (`Alt+Space`) — or open **System Settings → Window Management → Desktop
Effects → Adaptive Inverting Cursor**. If the effect is disabled, click
**Enable Effect** in the banner, pick a preset, and click **Apply**. Updating
may require a normal logout/login because Qt/KWin can retain an old plugin
mapping; never force-restart KWin. Full instructions: [INSTALL.md](INSTALL.md).

## Recommended Compact Configuration

This is the maintainer's compact personal recommendation, **not** a changed
package default or a replacement for the Smart Contrast preset:

- Shape: **Minimal**
- Interior: **Exact RGB inversion**
- Perimeter: **Local Adaptive Black/White**
- Perimeter thickness: **2 logical px**
- Cursor size: **22 px**
- Inversion strength: **100%**
- Regional radius: **3 logical px**
- Decision hysteresis: **0.02**
- Native fallback theme: **Bibata Original Ice**

Set the effect values in its KDE configuration page using **Compact
Recommended**, or customize the five basic controls (**Preset**, **Cursor
shape**, **Interior rendering**, **Perimeter style**, and **Perimeter
thickness**), drag the cursor across the interactive offline preview, and
expand **Advanced settings** when needed. Cursor theme and native cursor size
are separate KDE input settings (accessible via the KCM's **Configure KDE
Cursor Theme & Size…** button); Bibata is optional and is not bundled. The
complete GUI/terminal reference is in [docs/configuration.md](docs/configuration.md).

## Smart Contrast preset

The built-in **Smart Contrast (preferred)** preset remains intentionally
conservative: Minimal geometry, exact inversion, Local Adaptive B/W, 1 logical
px perimeter, Regional radius 3, and hysteresis 0.02. Regional analysis affects
only the perimeter decision; it never replaces or weakens the exact inverted
fill. The personal recommendation above changes only thickness and native
cursor size.

## Rendering modes

- **Windows Inverted:** exact strength-adjusted encoded RGB complement.
- **Adaptive B/W:** selects a pure black or white endpoint.
- **Minimum Contrast:** minimally corrects a deficient candidate toward an
  attainable endpoint.
- **Hybrid:** preserves an adequate complement and otherwise uses a pure
  endpoint.
- **Smart Contrast:** Windows Inverted interior plus Local Adaptive B/W edge.

Geometry, interior mode, perimeter style, thickness, cursor theme, and cursor
size are independent settings. See [docs/configuration.md](docs/configuration.md)
for every persisted key and enum.

## Build and test

The source build requires the KWin development headers matching the exact
runtime ABI. On the verified Fedora environment:

```sh
cmake -S . -B build -G Ninja -DBUILD_TESTING=ON \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DPython3_EXECUTABLE=/usr/bin/python3
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

The validation suite contains thirteen tests covering appstream metadata,
geometry, source policy, interactive preview rendering, KCM controls/presets,
the standalone Studio settings app, headless CLI and user profiles, shader
contracts, color math, transforms, schema, analysis policy, and the
deterministic canvas self-test. Nested compositor smoke testing is isolated
and never targets the live session. Translations can be extracted via
`./Messages.sh` into [`po/kwin_effect_adaptivecursor.pot`](po/kwin_effect_adaptivecursor.pot).
Packaging details are in
[packaging/kwin-effect-adaptivecursor.spec](packaging/kwin-effect-adaptivecursor.spec).

## Documentation

- [INSTALL.md](INSTALL.md) — verified RPM/source installation and recovery
- [COMPATIBILITY.md](COMPATIBILITY.md) — verified, unknown, and unsupported scope
- [docs/PACKAGING.md](docs/PACKAGING.md) — Fedora COPR, openSUSE OBS, Arch AUR, Debian/Neon, NixOS, and KDE Store publishing guide
- [docs/configuration.md](docs/configuration.md) — complete KConfig reference
- [docs/kcm-redesign-plan.md](docs/kcm-redesign-plan.md) — KCM control-center design and validation plan
- [docs/architecture.md](docs/architecture.md) — rendering pipeline and tradeoffs
- [docs/troubleshooting.md](docs/troubleshooting.md) — diagnosis and recovery
- [docs/faq.md](docs/faq.md) — Windows-style inversion, Wayland, Bibata, and KWin
- [AGENTS.md](AGENTS.md) — concise guide for maintainers and coding agents
- [SECURITY.md](SECURITY.md) — safe issue reporting and diagnostic redaction

## Limitations

The verified release scope is Fedora 45 x86_64, Plasma/KWin 6.8.3,
KWin 6.8.3-2.fc45, Qt 6.11.2, KF6 6.32.0, Wayland, OpenGL compositing, and
RGBA8 SDR/sRGB outputs. HDR/WCG, X11, GNOME, other distributions, future KWin
revisions, all cursor themes, hardware cursor/direct scanout behavior, and
physical performance benchmarking are not claimed as validated.

## Distribution roadmap

GitHub Releases ship the verified Fedora 45 RPM and SRPM (`kwin 6.8.3-2.fc45`)
alongside automated `x86_64`/`amd64` builds from `.github/workflows/release.yml`
for openSUSE Tumbleweed OBS (`packaging/kwin-effect-adaptivecursor.spec`), Arch
AUR (`packaging/arch/PKGBUILD` declares `x86_64` and `aarch64` for ARM builds),
Debian Testing/Neon (`debian/`), Fedora COPR (`.copr/Makefile`), and NixOS
(`flake.nix`), plus KDE Store discovery instructions in
[docs/PACKAGING.md](docs/PACKAGING.md).
Live KDE Wayland compositor validation remains Fedora 45 until each additional target is tested on hardware.

## License and attribution

The project code is GPL-2.0-or-later. The test-only KDE fake-input protocol
XML is retained under its upstream LGPL-2.1-or-later notice, and the guarded
private fake-input helper is MIT-licensed; see [LICENSES/](LICENSES/). The
implementation was technically informed by
[jinliu/kwin-effect-xorcursor](https://github.com/jinliu/kwin-effect-xorcursor),
but does not use fixed-function `GL_XOR` and does not copy its source.

Bibata assets are not bundled. Install Bibata separately if desired; the effect
works with native KDE cursor themes and does not make Bibata a dependency.

## Project status

v0.2.7 expands **Adaptive Cursor Studio** and workflow automation with headless
CLI switching (`--toggle`, `--preset`, `--status`, `--list-presets`), saved custom
user profiles, `[Effect-adaptivecursor]` INI snippet import, live `kwinrc` watcher
sync, a custom hex background swatch in the interactive preview, KDE/Qt i18n
template extraction (`po/kwin_effect_adaptivecursor.pot`), Arch `aarch64`
support, automated multi-distro release builds, and reproducible nested
compositor measurements on top of the verified KWin rendering pipeline.
