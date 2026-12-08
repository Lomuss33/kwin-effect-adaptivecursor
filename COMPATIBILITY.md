# Compatibility

This table is intentionally conservative.

| Area | Status | Detail |
|---|---|---|
| Distribution | **Verified** | Fedora 45 x86_64 |
| KWin ABI | **Verified** | 6.8.3-2.fc45; exact package dependency |
| Plasma | **Verified** | Plasma/KWin 6.8.3 |
| Qt/KF6 | **Verified** | Qt 6.11.2; KF6 6.32.0 on the release workstation |
| Architecture | **Verified** | x86_64 |
| Session | **Verified** | Wayland with OpenGL compositing |
| GPU | **Verified** | AMD graphics on the release workstation; nested GPU path tested |
| Outputs | **Verified on workstation** | Mixed scale, landscape/portrait, and multiple outputs |
| Color | **Verified** | RGBA8 SDR/sRGB |
| HDR/WCG | **Unsupported claim** | Not validated; do not assume colorimetric correctness |
| X11 | **Unknown/unsupported** | The effect targets KWin 6 Wayland APIs and has no X11 acceptance result |
| Other distributions | **CI-compiled, runtime untested** | Source builds and `ctest` suites are verified in CI containers for Arch Linux (`kwin 6.8`), openSUSE Tumbleweed (`kwin6 6.8`), and Debian Testing (`kwin 6.7`, with `-DADAPTIVECURSOR_ALLOW_UNVERIFIED_KWIN=ON`). Live Plasma session behavior is still verified only on Fedora 45 (`6.8.3-2.fc45`); rebuild against your distro's exact KWin package. |
| GNOME | **Unsupported** | This is a KWin effect, not a GNOME Shell extension |

The KWin render/effect ABI is private in practice. A newer or differently
patched KWin may require source changes and a rebuild. Fedora compatibility does
not imply compatibility with Arch, openSUSE, Debian, or every KDE distribution.
