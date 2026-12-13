# Distribution Packaging & KDE Store Guide

Because Adaptive Cursor links directly against KWin's C++ compositor plugin API (`KWin::kwin`), every Linux distribution must compile the effect against its own `kwin` development headers rather than sharing a universal binary or Flatpak.

When building outside the pinned Fedora release target (`kwin-devel 6.8.3-2.fc45`), pass:

```sh
-DADAPTIVECURSOR_ALLOW_UNVERIFIED_KWIN=ON
```

CMake automatically adapts between **KWin 6.8+** (`paintScreen() -> bool`, `TransferFunction::HLG`) and **KWin 6.6–6.7** (`paintScreen() -> void`).

## Supported packaging manifests in this repository

| Target | Entry Point | Notes |
|---|---|---|
| **Fedora 45 pinned RPM** | [`packaging/kwin-effect-adaptivecursor.spec`](../packaging/kwin-effect-adaptivecursor.spec) | Pins `kwin-devel = 6.8.3-2.fc45` (`copr_build 0`) |
| **Fedora COPR** | [`.copr/Makefile`](../.copr/Makefile) | Flips `copr_build 1` and generates SRPMs via `make_srpm` |
| **openSUSE Tumbleweed (OBS)** | [`packaging/kwin-effect-adaptivecursor.spec`](../packaging/kwin-effect-adaptivecursor.spec) | Uses `%if 0%{?suse_version}` conditionals (`kwin6-devel`, `%{_kf6_plugindir}`) |
| **Arch Linux (AUR)** | [`packaging/arch/PKGBUILD`](../packaging/arch/PKGBUILD), [`packaging/arch/.SRCINFO`](../packaging/arch/.SRCINFO) | Uses upstream release tag tarball (declares `x86_64` & `aarch64`), Ninja, and `ctest` |
| **Debian / KDE Neon / Kubuntu** | [`debian/control`](../debian/control), [`debian/rules`](../debian/rules) | Built and tested with `dpkg-buildpackage -b -us -uc` |
| **NixOS (Flake)** | [`flake.nix`](../flake.nix) | Uses `kdePackages` against pinned NixOS `kdePackages.kwin` |
| **Multi-distro Releases** | [`.github/workflows/release.yml`](../.github/workflows/release.yml) | Publishes `x86_64`/`amd64` openSUSE RPM, Debian `.deb`, Arch `pkg.tar.zst`, COPR SRPM, and `SHA256SUMS-multidistro` on `v*` tags |

## Localization template

Run `./Messages.sh` from the repository root to extract translatable strings
into [`po/kwin_effect_adaptivecursor.pot`](../po/kwin_effect_adaptivecursor.pot).
Added translation catalogs under `po/<lang>/kwin_effect_adaptivecursor.po` are
picked up by CMake (`ki18n_install(po)`). Note that distribution packaging specs
should also be updated (`%find_lang`) once `.po` catalogs are introduced.

## Publishing workflow checklists

### Fedora COPR (`copr.fedorainfracloud.org`)
1. Create project `adaptivecursor` on COPR (`fedora-44-x86_64`, `fedora-45-x86_64`, `fedora-rawhide-x86_64`).
2. Add package `kwin-effect-adaptivecursor` using **Source Type: SCM (Git)** (`https://github.com/Lomuss33/kwin-effect-adaptivecursor`) and **Method: `make_srpm`**.
3. Wire COPR's webhook URL into GitHub **Settings -> Webhooks** for automatic rebuilds.

### openSUSE Build Service (`build.opensuse.org`)
1. Add package `kwin-effect-adaptivecursor` using an OBS `_service` (`obs_scm` or Git tag archive named `kwin-effect-adaptivecursor-<version>.tar.gz` with root folder `adaptive-cursor-effect-<version>`).
2. Point OBS at `packaging/kwin-effect-adaptivecursor.spec` (`openSUSE_Tumbleweed` / `Slowroll` x86_64).

### Arch User Repository (`aur.archlinux.org`)
1. Update `pkgver`/`pkgrel` in [`packaging/arch/PKGBUILD`](../packaging/arch/PKGBUILD).
2. Run `updpkgsums` and regenerate `.SRCINFO` (`makepkg --printsrcinfo > .SRCINFO`) so the GitHub tag tarball checksum is pinned rather than `SKIP`.
3. Push `PKGBUILD` and `.SRCINFO` to `ssh://aur@aur.archlinux.org/kwin-effect-adaptivecursor.git`.

### KDE Store (`store.kde.org`)
KDE System Settings' built-in **Get New Desktop Effects** (`KNewStuff`) only installs scripted QML/JS packages and cannot compile C++ KWin plugins. You can still publish Adaptive Cursor on `store.kde.org` for user discovery:

1. Sign in at `store.kde.org` (KDE Identity / Pling) and click **Add Product** -> **KWin Effects** (or **Qt/KDE Applications**).
2. Upload [`assets/studio-dark-presets.png`](../assets/studio-dark-presets.png) and [`assets/kcm-control-center.png`](../assets/kcm-control-center.png), and copy the summary from [`src/kcm/org.kde.adaptivecursor.metainfo.xml`](../src/kcm/org.kde.adaptivecursor.metainfo.xml).
3. Add **External Links** (and optionally the source tarball) pointing to GitHub Releases, Fedora COPR, AUR, and OBS.
4. State clearly at the top of the product description: *"Native C++ KWin 6 Wayland effect — install via distro package (COPR / RPM / AUR / OBS / `.deb`) or build from source; cannot be installed via System Settings 'Get New Effects'."*
