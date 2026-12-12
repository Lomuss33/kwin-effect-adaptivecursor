# Interactive browser demo

This directory is a dependency-free illustration of Adaptive Cursor. Open
`index.html` through a static server, for example:

```sh
python3 -m http.server 8765 --directory site
```

On a touchscreen, drag below the preview cursor; the cursor is offset above
the contact point. The stage captures the drag so it can continue beyond its
edges, making the bottom of the surface reachable. A mouse or pen stays aligned
with its hotspot. Click the stage to lock the mouse position and click again to
release it; settings keep it locked. Center and Reset release the lock. With
the stage focused, Space or Enter toggles the lock and Escape releases it.
Arrow keys move the cursor and release the lock; Shift moves faster.
On the All surfaces stage, move over the invisible area at the center of
each background tile to explore eight cursor examples, or press 1 through 8 while
the stage is focused. The click, link and drag examples demonstrate a press;
reduced-motion preferences show a still pressed cursor. The Minimal arrow uses the same polygon as KWin and the
Studio preview. Other shapes are representative: KWin obtains their actual
images and hotspots from the active native theme or cursor source.
The target areas adapt to the tile size, and short screens can scroll the
surface and settings panels to reach every control. When the settings panel has
enough room, shape, fill and edge choices appear as direct buttons; compact
panels use dropdowns. Both views keep the same selection when resized.
The light/dark choice is remembered in the browser when local storage is available.
Changing a setting centers the preview cursor when it is unlocked; if a stage
drag is still active, it centers after the drag ends.
Use the stage-edge handle to hide or restore the panels. Click or press Enter,
or drag down/up in portrait and right/left in a wide window. The handle remains
visible on touchscreens and is keyboard accessible. A short intentional flick
also opens or closes the panels; a canceled gesture returns to its prior state.

Run the demo checks with `node --test site/tests/*.test.js`.

The stage is generated locally in the browser; it does not read the desktop,
change cursor settings, or contact a service. Its arrow geometry, preview scaling and regional black/white decision follow
the native Studio preview. Cursor themes, KWin GPU processing and temporal
hysteresis are not reproduced in the browser.
The real effect is verified for the configuration described in
[COMPATIBILITY.md](../COMPATIBILITY.md).

GitHub Pages publishes the root of the `gh-pages` branch. Changes in this
folder must also be published to that branch to update the live demo. Keep the
source in this directory and the published files in sync.
