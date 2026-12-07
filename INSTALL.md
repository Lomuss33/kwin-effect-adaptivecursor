# Installation

## Verified Fedora RPM

The published v0.2.5 RPM is a Fedora 45 x86_64 build for exactly:
`kwin`, `kwin-common`, `kwin-libs`, and `kwin-devel` `6.8.3-2.fc45`.
Verify those packages before installing:

```sh
rpm -q kwin kwin-common kwin-libs kwin-devel
rpm -K --nosignature kwin-effect-adaptivecursor-0.2.5-1.fc45.x86_64.rpm
sha256sum -c SHA256SUMS
sudo dnf upgrade ./kwin-effect-adaptivecursor-0.2.5-1.fc45.x86_64.rpm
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
