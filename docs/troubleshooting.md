# Troubleshooting

## The effect does not load

Check OpenGL compositing and the exact KWin packages:

```sh
rpm -q kwin kwin-common kwin-libs
busctl --user call org.kde.KWin /Effects org.kde.kwin.Effects isEffectLoaded s adaptivecursor
```

The Fedora RPM intentionally requires KWin `6.8.3-2.fc45`. Rebuild for a
changed KWin revision; do not force installation.

## The cursor disappears or rendering fails

Disable the effect in Desktop Effects. The implementation is designed to fail
closed to the native cursor. Preserve crash diagnostics and do not disable core
dumps as a workaround.

## Changes do not appear after an update

KWin/Qt can retain a shared-library mapping after logical unload. Disable and
unload the effect before replacement, then use a normal logout/login boundary
if necessary. Never terminate KWin automatically.

## Cursor size or theme changes

Use KDE's Cursor Theme page or:

```sh
plasma-apply-cursortheme Bibata-Original-Ice --size 22
```

This setting is separate from effect configuration and may require a Plasma
session restart to display correctly.

## Mixed outputs, HDR, and X11

Mixed scale/rotation is tested on the release workstation. HDR/WCG and X11 are
not claimed as validated. See [COMPATIBILITY.md](../COMPATIBILITY.md).
