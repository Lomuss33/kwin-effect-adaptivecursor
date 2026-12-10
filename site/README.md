# Interactive browser demo

This directory is a dependency-free illustration of Adaptive Cursor. Open
`index.html` through a static server, for example:

```sh
python3 -m http.server 8765 --directory site
```

The stage is generated locally in the browser; it does not read the desktop,
change cursor settings, or contact a service. Its geometry and local black/white
decision are simplified illustrations, not the KWin shader implementation.
The real effect is verified for the configuration described in
[COMPATIBILITY.md](../COMPATIBILITY.md).

GitHub Pages publishes the root of the `gh-pages` branch. Changes in this
folder must also be published to that branch to update the live demo. Keep the
source in this directory and the published files in sync.
