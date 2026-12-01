# Agent guide

## Purpose and scope

Adaptive Cursor is a native C++ KWin 6 effect for KDE Plasma Wayland. It
recolors the cursor from the already-composited local background and preserves
native cursor semantics where safe. Do not start a new cursor feature phase
without an explicit request.

## Important locations

- `src/adaptivecursor.cpp`, `src/adaptivecursor.h`: KWin effect lifecycle,
  cursor ownership, local copy, analysis, composition, repainting.
- `src/shaders/`: background statistics, categorical state, and final draw.
- `src/cursorgeometry.*`, `src/cursorsourceresolver.*`: Minimal geometry and
  conservative source policy.
- `src/adaptivecursorconfig.kcfg`, `src/kcm/`: persisted settings and KCM.
- `tests/`: C++ and Python regression contracts.
- `packaging/kwin-effect-adaptivecursor.spec`: strict Fedora RPM metadata.
- `docs/`: configuration, architecture, compatibility, FAQ, and recovery.

## Build and test

```sh
cmake -S . -B build -G Ninja -DBUILD_TESTING=ON \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DPython3_EXECUTABLE=/usr/bin/python3
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

The effect requires the exact KWin development ABI documented in
`COMPATIBILITY.md`. Package work uses the RPM spec and a clean source archive;
do not install directly into `/usr`.

## Rendering invariants

Keep exact encoded RGB inversion, binary endpoint decisions, independent
perimeter controls, 0–8 logical-pixel fractional thickness, logical hotspots,
transparent padding, premultiplied blending, output transforms, and localized
repaint. Minimal geometry may replace only a verified static canonical theme
arrow. Surface cursors, semantic non-arrows, animations, delayed/unresolved
sources, and failures remain native.

Analysis is GPU-resident and currently validated for RGBA8 SDR/sRGB. Do not
claim HDR correctness. Preserve the no-synchronous-readback design and exact
GL-state restoration.

## Native cursor and KWin safety

The effect owns at most one hide reference and must fail closed to native cursor
rendering. KWin may retain a shared-library mapping after an effect is logically
unloaded; replacing a plugin binary does not prove that the running compositor
uses the new mapping. Never terminate or restart an existing live KWin session
automatically. Installation, enablement, and logout/login boundaries require
user awareness and approval.

Do not change live cursor settings or `kwinrc` during tests. Nested tests must
use their private runtime, D-Bus session, Wayland socket, and guarded fake-input
client.
