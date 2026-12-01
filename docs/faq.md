# FAQ

**How do I get a Windows-style inverted cursor on Linux?** Install Adaptive
Cursor on a compatible KDE Plasma/KWin Wayland system and choose Exact RGB
inversion or Smart Contrast.

**Can KDE Plasma invert mouse cursor colors?** Adaptive Cursor adds this as a
native KWin effect; a static cursor theme cannot invert arbitrary pixels behind
it.

**How can I use an inverted cursor on Wayland?** Use the KWin effect, not an
X11-only cursor utility. The verified release targets Fedora 45/KWin
6.8.3-2.fc45.

**Why does an inverted cursor disappear on gray backgrounds?** A complement can
have weak contrast. Use Hybrid, Minimum Contrast, or a black/white perimeter.
Smart Contrast intentionally keeps the exact complement in the interior and
adds a binary local edge.

**How can I make the Linux cursor more visible?** Use a perimeter, Minimal
geometry, or a larger native cursor size. Bibata is optional and not bundled.

**Can I add a black or white outline?** Yes. Perimeter styles include fixed
black, fixed white, dual, opposite, RGB complement, and Local Adaptive B/W.

**Can I change perimeter thickness?** Yes, independently from 0 to 8 logical px
in 0.25-pixel increments.

**Can I use Bibata?** Yes, as a separately installed native KDE cursor theme.
Adaptive Cursor does not bundle Bibata or make it a dependency.

**Does it work with GNOME?** No compatibility is claimed; this is a KWin effect.

**Does it work on Arch Linux?** Unknown. Rebuild and validate against the exact
Arch KWin ABI; Fedora packages are not universal.

**Does it work on Fedora?** Fedora 45 x86_64 with KWin 6.8.3-2.fc45 is verified.
Other Fedora/KWin revisions require validation.

**How do I install the correct KWin plugin version?** Use the RPM whose exact
KWin dependencies match your system, or rebuild from source. Never bypass RPM
requirements.

**Does it require a custom KWin fork?** No. It uses the installed KWin effect
interfaces, but the render ABI is private in practice and must match.

**Does it need a root daemon?** No. It is a user-session KWin plugin.

**How do I disable or uninstall it?** Disable it in Desktop Effects, then run
`sudo dnf remove kwin-effect-adaptivecursor` for an RPM install.

**Why might logout be required after updating?** Qt/KWin may retain the old
shared-library mapping after logical unload. A normal logout/login establishes a
clean plugin mapping boundary.
