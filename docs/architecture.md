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
