# Installation

## Verified Fedora RPM

The published v0.2.7 RPM is a Fedora 45 x86_64 build for exactly:
`kwin`, `kwin-common`, `kwin-libs`, and `kwin-devel` `6.8.3-2.fc45`.
Verify those packages before installing:

```sh
rpm -q kwin kwin-common kwin-libs kwin-devel
rpm -K --nosignature kwin-effect-adaptivecursor-0.2.7-1.fc45.x86_64.rpm
sha256sum -c SHA256SUMS
sudo dnf upgrade ./kwin-effect-adaptivecursor-0.2.7-1.fc45.x86_64.rpm
```

## Automated Fedora COPR builds

This repository includes [`.copr/Makefile`](.copr/Makefile) for automated **Fedora COPR** builds across Fedora chroots (`fedora-44-x86_64`, `fedora-45-x86_64`, `fedora-rawhide-x86_64`):

1. Create a COPR project on `copr.fedorainfracloud.org` and add package **`kwin-effect-adaptivecursor`** using **Source Type: `Custom method` / `SCM (Git)`** with `make_srpm` (`Build SRPM using .copr/Makefile` from `https://github.com/Lomuss33/kwin-effect-adaptivecursor`).
2. Point the GitHub repository webhook at the COPR project URL so every push automatically triggers a fresh SRPM + chroot build matching that Fedora release's `kwin-devel`.
3. Once published, Fedora users can install and update directly with:
   ```sh
   sudo dnf copr enable <copr-owner>/adaptivecursor
   sudo dnf install kwin-effect-adaptivecursor
   ```

The local RPM is unsigned; the SHA-256 checksum and RPM payload/header
integrity checks are the provenance checks. Do not bypass dependencies or
force a plugin built for another KWin revision.

After installation, launch **Adaptive Cursor** directly from the KDE
Application Launcher or KRunner (`Alt+Space`), or open **System Settings →
Window Management → Desktop Effects → Adaptive Inverting Cursor**. If the
effect is disabled, click **Enable Effect** in the banner, choose a preset, and
click **Apply**. The package is disabled by default and has no install scriptlet
that changes your session.

## Other KDE distributions & KDE Store

Native packaging manifests for additional KDE Plasma 6 distributions live in this repository (built with `-DADAPTIVECURSOR_ALLOW_UNVERIFIED_KWIN=ON` across KWin 6.6–6.8+):

- **Arch Linux / AUR (`x86_64`, `aarch64`):** [`packaging/arch/PKGBUILD`](packaging/arch/PKGBUILD) & [`.SRCINFO`](packaging/arch/.SRCINFO)
- **openSUSE Tumbleweed (OBS):** [`packaging/kwin-effect-adaptivecursor.spec`](packaging/kwin-effect-adaptivecursor.spec) (`%if 0%{?suse_version}`)
- **Debian Testing / KDE Neon / Kubuntu (Plasma 6):** [`debian/`](debian/control) (`dpkg-buildpackage -b -us -uc`)
- **NixOS:** [`flake.nix`](flake.nix) (`nix build`)

For maintainer publishing instructions—including **openSUSE OBS**, **Arch AUR**, and listing on the **KDE Store** (`store.kde.org`)—see [`docs/PACKAGING.md`](docs/PACKAGING.md).

## Build and install from source

Install the Fedora development packages named in
`packaging/kwin-effect-adaptivecursor.spec`, then:

```sh
cmake -S . -B build -G Ninja -DBUILD_TESTING=ON \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DPython3_EXECUTABLE=/usr/bin/python3
cmake --build build --parallel
ctest --test-dir build --output-on-failure
DESTDIR="$PWD/stage" cmake --install build --prefix /usr
./packaging/check-staged.sh stage
```

For a system install, build a distribution package instead of copying modules
into a running compositor.

## Updating, removing, and recovery

KWin can retain a mapped plugin library after logical unload. Before replacing
an installed module, disable/unload the effect through KDE, install the package,
and use a normal logout/login if the mapping cannot be proven clean. Never
force-restart or kill KWin automatically.

Remove with:

```sh
sudo dnf remove kwin-effect-adaptivecursor
```

Emergency recovery: disable the effect in Desktop Effects or run
`kwriteconfig6 --file "$HOME/.config/kwinrc" --group Plugins \
--key adaptivecursorEnabled false`, then use a normal session boundary if
needed. Reinstall/rebuild only for the matching KWin ABI.
