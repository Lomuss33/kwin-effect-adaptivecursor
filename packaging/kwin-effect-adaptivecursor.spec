# SPDX-FileCopyrightText: 2026 Lovro Music
# SPDX-License-Identifier: GPL-2.0-or-later

# Set to 1 by .copr/Makefile for automated Fedora COPR builds across updated
# Fedora KWin packages; release builds keep the verified host EVR pinned.
%global copr_build 0

%if 0%{?suse_version}
%global __builder ninja
%global kwin_plugindir %{_kf6_plugindir}/kwin/effects
%global adaptive_allow_unverified ON
%else
%global kwin_plugindir %{_qt6_plugindir}/kwin/effects
%if %{copr_build}
%global adaptive_allow_unverified ON
%else
%global adaptive_allow_unverified OFF
%endif
%endif

# This candidate is deliberately tied to the KWin build it was compiled with.
# Update this value together with the kwin-devel/runtime package used for the
# build; do not install a plugin built against a different KWin revision.
%global kwin_evr 6.8.3-2.fc45

Name:           kwin-effect-adaptivecursor
Version:        0.2.8
Release:        1%{?dist}
Summary:        Adaptive accessibility cursor effect for KDE Plasma 6
License:        GPL-2.0-or-later
URL:            https://github.com/Lomuss33/kwin-effect-adaptivecursor
Source0:        %{name}-%{version}.tar.gz

%if 0%{?suse_version}
BuildRequires:  AppStream
BuildRequires:  cmake
BuildRequires:  gcc-c++
BuildRequires:  kf6-extra-cmake-modules
BuildRequires:  kf6-filesystem
BuildRequires:  kf6-kcmutils-devel
BuildRequires:  kf6-kconfig-devel
BuildRequires:  kf6-kconfigwidgets-devel
BuildRequires:  kf6-kcoreaddons-devel
BuildRequires:  kf6-ki18n-devel
BuildRequires:  kf6-kwindowsystem-devel
BuildRequires:  kwin6-devel >= 6.6.0
BuildRequires:  libdrm-devel
BuildRequires:  libepoxy-devel
BuildRequires:  ninja
BuildRequires:  pkgconf-pkg-config
BuildRequires:  python3
BuildRequires:  qt6-base-devel >= 6.6.0
BuildRequires:  qt6-declarative-devel >= 6.6.0
BuildRequires:  qt6-macros
BuildRequires:  vulkan-headers
BuildRequires:  wayland-devel
Requires:       kwin6 >= 6.6.0
%else
BuildRequires:  cmake
BuildRequires:  extra-cmake-modules >= 6.30
BuildRequires:  gcc-c++
BuildRequires:  libdrm-devel
BuildRequires:  libepoxy-devel
BuildRequires:  kf6-kconfig-devel
BuildRequires:  kf6-kconfigwidgets-devel
BuildRequires:  kf6-kcoreaddons-devel
BuildRequires:  kf6-ki18n-devel
BuildRequires:  kf6-kcmutils-devel
BuildRequires:  python3
BuildRequires:  qt6-qtbase-devel >= 6.11
%if %{copr_build}
BuildRequires:  kwin-devel%{?_isa} >= 6.6.0
Requires:       kwin%{?_isa} >= 6.6.0
Requires:       kwin-common%{?_isa} >= 6.6.0
Requires:       kwin-libs%{?_isa} >= 6.6.0
%else
BuildRequires:  kwin-devel%{?_isa} = %{kwin_evr}

# KWin effect modules consume KWin's private-in-practice render ABI. Requiring
# the exact tested host package is intentional; rebuild after a KWin update.
Requires:       kwin%{?_isa} = %{kwin_evr}
Requires:       kwin-common%{?_isa} = %{kwin_evr}
Requires:       kwin-libs%{?_isa} = %{kwin_evr}
%endif
%endif

%description
Adaptive Inverting Cursor is a native KWin 6 effect that preserves cursor
semantics, size and hotspot while rendering a local accessibility cursor. It
supports exact RGB inversion, binary contrast correction, independent cursor
geometry and perimeter controls, and a stabilized locally adaptive black/white
perimeter. The effect is disabled by default and does not install a daemon,
input hook or screen-capture process.

%prep
%autosetup -n adaptive-cursor-effect-%{version}

%build
%if 0%{?suse_version}
%cmake -G Ninja -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DPython3_EXECUTABLE=%{__python3} \
    -DADAPTIVECURSOR_ALLOW_UNVERIFIED_KWIN=%{adaptive_allow_unverified}
%else
%cmake -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DPython3_EXECUTABLE=%{__python3} \
    -DADAPTIVECURSOR_ALLOW_UNVERIFIED_KWIN=%{adaptive_allow_unverified}
%endif
%cmake_build

%check
%if 0%{?suse_version}
%ctest
%else
%ctest --output-on-failure
%endif

%install
%cmake_install
# These modules must be clean Qt/KWin plugins, not executables with a build
# tree RPATH. The test also catches accidental installation outside the two
# intended plugin directories.
find %{buildroot}%{kwin_plugindir} -type f -name '*.so' -print | sort
count=$(find %{buildroot}%{kwin_plugindir} -type f -name '*.so' | wc -l)
test "$count" -eq 2
! readelf -d %{buildroot}%{kwin_plugindir}/plugins/adaptivecursor.so | grep -E 'RPATH|RUNPATH'
! readelf -d %{buildroot}%{kwin_plugindir}/configs/kwin_adaptivecursor_config.so | grep -E 'RPATH|RUNPATH'
! readelf -d %{buildroot}%{_bindir}/adaptivecursor-settings | grep -E 'RPATH|RUNPATH'

%files
%license LICENSES/GPL-2.0-or-later.txt
%doc README.md
%{_bindir}/adaptivecursor-settings
%{kwin_plugindir}/plugins/adaptivecursor.so
%{kwin_plugindir}/configs/kwin_adaptivecursor_config.so
%{_datadir}/applications/org.kde.adaptivecursor.desktop
%{_datadir}/metainfo/org.kde.adaptivecursor.metainfo.xml
%{_datadir}/icons/hicolor/scalable/apps/org.kde.adaptivecursor.svg

%changelog
* Sun Dec 13 2026 Lovro Music <lovro@example.invalid> - 0.2.8-1
- Redesign Adaptive Cursor Studio: full-bleed sharp-cornered layout, responsive down to 360x480, blue/purple control color roles, and reliable Studio/Light/System theme switching.
- Rework the interactive preview toolbar with a sample menu, per-sample colors, Invert, and Reset.
- New four-surface application logo.
- Harden the KWin repaint/fail-closed path and seed cursor metrics at startup and on reconfigure.
- Enable PIE, full RELRO, NX stack, and stack protector hardening; reject Unicode/ANSI smuggling in profile, INI, and CLI input.

* Tue Dec 08 2026 Lovro Music <lovro@example.invalid> - 0.2.7-1
- Add headless CLI quick controls (--toggle, --preset, --status, --list-presets) for global shortcuts and scripts.
- Add custom named user profiles (Save/Delete in Studio and adaptivecursorrc storage) plus [Effect-adaptivecursor] INI snippet importer and live kwinrc QFileSystemWatcher sync.
- Add Custom Hex Color swatch and color picker to the interactive cursor preview.
- Add KDE/Qt i18n extraction (Messages.sh, ki18n_install, po/kwin_effect_adaptivecursor.pot), Arch aarch64 packaging support, multi-distro release workflow, and isolated nested overhead measurements (tools/measure_nested.sh).

* Tue Dec 08 2026 Lovro Music <lovro@example.invalid> - 0.2.6-6
- Capture live KDE Plasma 6 Wayland screenshot for README/AppStream and fix real-desktop font truncation on Native Pointer card and preview header.
- Add .copr/Makefile and copr_build spec conditional for automated Fedora COPR builds alongside pinned release builds.

* Mon Dec 07 2026 Lovro Music <lovro@example.invalid> - 0.2.6-5
- Persist Studio theme mode preference across launches, eliminate Tab 2 vertical scrollbar, and update v0.2.6 documentation/screenshots.

* Mon Dec 07 2026 Lovro Music <lovro@example.invalid> - 0.2.6-4
- Tune initial Studio window sizing (980x670, screen-bounded), remove duplicated actions/labels, reorder sample pills and presets cleanly, add contextual enablement, and make telemetry widgets palette-aware.

* Mon Dec 07 2026 Lovro Music <lovro@example.invalid> - 0.2.6-3
- Add 6x Tip Pixel Loupe, live log-scale WCAG Contrast Transfer Scope, active GPU shader pipeline graph, live kwinrc INI exporter, keyboard shortcuts, and 3-way Studio theme switcher.

* Mon Dec 07 2026 Lovro Music <lovro@example.invalid> - 0.2.6-2
- Compact preview sample strip padding and elide inspector readout cleanly on split-pane widths.

* Mon Dec 07 2026 Lovro Music <lovro@example.invalid> - 0.2.6-1
- Add standalone adaptivecursor-settings desktop app with two-column Live Stage, custom-painted ProfileCard tiles, segmented Fine Tuning/System views, and debounced Live Apply sync.
- Point org.kde.adaptivecursor.desktop directly to adaptivecursor-settings while preserving KCM support in System Settings.

* Mon Dec 07 2026 Lovro Music <lovro@example.invalid> - 0.2.5-3
- Redesign SVG emblem as a QtSvg-safe crisp split dark/light adaptive cursor badge.
- Group KCM sections into Breeze-native cards with embedded header logo, profile cards, and full-width aligned form controls.
- Polish interactive preview with rounded canvas corners, inspector pill bar, and clearer drag/sample contrast.

* Mon Dec 07 2026 Lovro Music <lovro@example.invalid> - 0.2.5-2
- Fix external cursor substitute 1-frame check order in paintScreen and null-guard Cursors::self().
- Reload KWin config singleton on KCM load(), remove dead state fields, and eliminate strict sign-conversion warnings.
- Fix fake_input proxy cleanup on version-mismatch error exit in private_fake_input.c.

* Mon Dec 07 2026 Lovro Music <lovro@example.invalid> - 0.2.5-1
- Add standalone KDE Application Menu launcher (org.kde.adaptivecursor.desktop), AppStream metainfo, and SVG icon.
- Add live under-cursor color/contrast inspector with edge-protection readout and keyboard sample cycling.
- Wrap KCM form in a scroll-safe container, add conditional Enable Effect banner, and fix Defaults/Load hash-order sync.
- Add missing libdrm-devel BuildRequires for clean Fedora builds.

* Mon Dec 07 2026 Lovro Music <lovro@example.invalid> - 0.2.4-2
- Add standalone KDE Application Menu launcher (org.kde.adaptivecursor.desktop) and SVG icon.
- Add live under-cursor color/contrast inspector and keyboard arrow navigation to preview.
- Add conditional Enable Effect banner when KWin has adaptivecursor unloaded and fix Defaults/Load sync.

* Mon Dec 07 2026 Lovro Music <lovro@example.invalid> - 0.2.4-1
- Redesign the KDE System Settings KCM with quick preset actions and collapsed Advanced settings.
- Add an interactive draggable cursor preview with selectable background samples.
- Add a separate KDE Cursor Theme & Size launcher and conditional KWin support warning.
- Add automated KCM widget coverage while preserving KConfig ABI and rendering pipeline.

* Tue Dec 01 2026 Lovro Music <lovro@example.invalid> - 0.2.3-1
- Add Smart Contrast: exact RGB-inverted fill with locally adaptive B/W edge.
- Reuse nearest-filtered Regional state and Schmitt hysteresis for crisp stability.
- Append preset and perimeter values without renumbering existing configurations.

* Tue Dec 01 2026 Lovro Music <lovro@example.invalid> - 0.2.2-1
- Add the Ultimate Adaptive preset with conservative Minimal arrow geometry.
- Add GPU-resident Automatic, Regional and Whole Cursor contrast decisions.
- Add coherent Opposite/RGB-complement perimeters and 0-8 px fractional width.
- Preserve v0.2.1 persisted enum values and fail closed to the native cursor.

* Sun Nov 29 2026 Lovro Music <lovro@example.invalid> - 0.2.1-1
- Correct texture orientation, rotated-output crop sizing and cursor UV mapping.
- Preserve valid complements and minimally correct deficient contrast.
- Filter faint shadow tails and composite logical-pixel outlines under the core.
- Add coordinate, alpha, color and multi-mode nested regression coverage.

* Sun Nov 29 2026 Lovro Music <lovro@example.invalid> - 0.2.0-1
- Add selectable cursor modes, presets and minimum-contrast correction.
- Keep installation disabled by default and require the exact tested KWin ABI.
