# Architecture

Adaptive Cursor is a native KWin effect, not a static XCursor theme and not an
external screen-capture or input process.

## Frame pipeline

`EffectsHandler::cursorImage()` / native source → conservative geometry policy
→ local composited-background copy → GPU statistics → categorical state →
exact/binary interior → independent perimeter dilation → premultiplied KWin
composition.

The effect hides the native cursor only while it owns one hide reference. It
releases that reference on failure or when another cursor substitute is active.
Native semantic shapes, Wayland surface cursors, animations, delayed sprites,
non-arrow shapes, and unresolved sources remain native. Minimal geometry is a
small antialiased arrow mask on the native physical canvas with the original
DPR and logical hotspot.

## GPU analysis

For adaptive decisions the effect allocates per-output RGBA8 state textures with
nearest filtering. Passes are: 16×16 cursor-weighted local statistics, fixed
16×16-to-1×1 reduction, global categorical ping-pong state, local per-pixel and
regional categorical ping-pong state, then final draw. Schmitt state is updated
on the GPU; there is no synchronous GPU-to-CPU readback.

The local background is copied from the already-rendered KWin target only over
the padded cursor rectangle. Output transforms and texture matrices are kept
separate. If the padded cursor crosses outputs, aggregate state is bypassed for
a deterministic current-frame per-pixel fallback.

## Color and composition

RGBA8 samples are decoded once according to the render target transfer function;
the validated release scope is SDR/sRGB. Exact inversion is the encoded RGB
complement. The cursor is composed with premultiplied alpha and KWin's source-
over blend. Dilation uses fixed GLSL loops through the 0–8 logical-pixel range,
preserving transparent padding and alpha holes.

The tradeoff is deliberate: this gives local adaptation and native semantics at
the cost of a small copy, analysis passes, state textures, and cursor draw per
repaint. No claim is made about zero overhead or HDR correctness.

## Measured nested compositor overhead

[`tools/measure_nested.sh`](../tools/measure_nested.sh) measures `kwin_wayland`
process CPU time and resident memory (`VmRSS`) in an isolated
`kwin_wayland --virtual` compositor on Fedora 45 (`kwin 6.8.3-2.fc45`) with an
identical animated Wayland client (`wayland_test_canvas.py --animate`) and active
virtual pointer (`private-fake-input` at 50 ms intervals):

| Case | CPU s (8.001 s wall) | KWin CPU % | `VmRSS` start (KiB) | `VmRSS` end (KiB) |
|---|---|---|---|---|
| `disabled` | 0.170 s | 2.12% | 227008 | 227008 |
| `enabled-hybrid` | 0.190 s | 2.37% | 239160 | 239160 |
| `enabled-smart-contrast` | 0.190 s | 2.37% | 238232 | 238232 |

Scope caveat: these numbers come from a single run in an isolated nested
software/virtual KWin session at 10 ms `SC_CLK_TCK` kernel-tick resolution
(a 0.170 s vs 0.190 s delta is two kernel clock ticks) and quantify compositor
process CPU/RSS under that synthetic test workload. They do **not** measure
physical DRM scanout GPU frame time, hardware cursor planes, or display power
consumption.
