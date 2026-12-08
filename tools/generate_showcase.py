#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lovro Music
# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate deterministic SVG illustrations for the Adaptive Cursor README.

The arrow coefficients and logical-size calculation mirror
src/cursorgeometry.cpp. Colors mirror the shader's encoded-RGB inversion and
bestBlackOrWhite() decision: sRGB is decoded once for the decision, while the
interior uses the encoded complement. These are illustrations, not compositor
screenshots.
"""

from __future__ import annotations

import argparse
import math
from pathlib import Path
from typing import Callable, Iterable

RGB = tuple[float, float, float]
ColorAt = Callable[[float, float], RGB]

TILE_W = 300
TILE_H = 225
GRID_COLUMNS = 4
DEMO_CURSOR_SIZE = 22.0
DEMO_SCALE = 7.2
PREFERRED_OUTLINE = 2.0
SAMPLE_CELL = 3.0

# Exact source geometry from src/cursorgeometry.cpp.
SOURCE_HOTSPOT = (0.0, 0.0)
SOURCE_POINTS = (
    (0.00, 0.00),
    (0.02, 0.72),
    (0.20, 0.54),
    (0.36, 0.84),
    (0.48, 0.77),
    (0.32, 0.48),
    (0.62, 0.47),
)


def clamp(value: float, low: float = 0.0, high: float = 1.0) -> float:
    return max(low, min(high, value))


def srgb_to_linear(value: float) -> float:
    value = clamp(value)
    return value / 12.92 if value <= 0.04045 else ((value + 0.055) / 1.055) ** 2.4


def luminance(color: RGB) -> float:
    return sum(channel * weight for channel, weight in zip(
        (srgb_to_linear(v) for v in color), (0.2126, 0.7152, 0.0722)))


def contrast(first: float, second: float) -> float:
    return (max(first, second) + 0.05) / (min(first, second) + 0.05)


def best_endpoint(background: RGB) -> RGB:
    value = luminance(background)
    black = contrast(value, 0.0)
    white = contrast(value, 1.0)
    return (0.0, 0.0, 0.0) if black >= white else (1.0, 1.0, 1.0)


def invert(color: RGB) -> RGB:
    return tuple(1.0 - value for value in color)  # encoded RGB, exactly


def minimum_corrected(background: RGB, candidate: RGB, target: float = 4.5) -> RGB:
    if contrast(luminance(background), luminance(candidate)) >= target:
        return candidate
    endpoint = best_endpoint(background)
    if contrast(luminance(background), luminance(endpoint)) < target:
        return endpoint
    low, high = 0.0, 1.0
    for _ in range(10):
        middle = (low + high) / 2.0
        trial = tuple(a + (b - a) * middle for a, b in zip(candidate, endpoint))
        if contrast(luminance(background), luminance(trial)) >= target:
            high = middle
        else:
            low = middle
    return tuple(a + (b - a) * high for a, b in zip(candidate, endpoint))


def rgb_hex(color: RGB) -> str:
    return "#%02X%02X%02X" % tuple(round(clamp(v) * 255) for v in color)


def source_arrow_points() -> tuple[tuple[float, float], ...]:
    logical_width = DEMO_CURSOR_SIZE
    logical_height = DEMO_CURSOR_SIZE
    hotspot_x, hotspot_y = SOURCE_HOTSPOT
    available_width = logical_width - hotspot_x - 0.5
    available_height = logical_height - hotspot_y - 0.5
    unit = min(
        logical_width * 0.88,
        logical_height * 0.88,
        available_width / 0.62,
        available_height / 0.84,
    )
    if unit < 8.0:
        raise ValueError("demo size is too small for the source geometry")
    return tuple((hotspot_x + x * unit, hotspot_y + y * unit)
                 for x, y in SOURCE_POINTS)


def path_data(points: Iterable[tuple[float, float]], scale: float,
              center_x: float, center_y: float) -> str:
    points = tuple(points)
    min_x = min(x for x, _ in points)
    max_x = max(x for x, _ in points)
    min_y = min(y for _, y in points)
    max_y = max(y for _, y in points)
    tx = center_x - (min_x + max_x) * scale / 2.0
    ty = center_y - (min_y + max_y) * scale / 2.0
    scaled = [(x * scale + tx, y * scale + ty) for x, y in points]
    commands = [f"M {scaled[0][0]:.2f},{scaled[0][1]:.2f}"]
    commands.extend(f"L {x:.2f},{y:.2f}" for x, y in scaled[1:])
    commands.append("Z")
    return " ".join(commands)


def tile_defs(index: int, kind: str, x: float = 0.0, y: float = 0.0) -> tuple[str, str, str]:
    """Return SVG definitions and fill IDs for background and its complement."""
    bg = f"bg-{index}"
    inv_bg = f"inv-bg-{index}"
    if kind == "gradient":
        definition = f"""
    <linearGradient id="{bg}" gradientUnits="userSpaceOnUse" x1="{x:g}" y1="{y:g}" x2="{x+TILE_W:g}" y2="{y:g}">
      <stop offset="0" stop-color="#050505"/><stop offset="1" stop-color="#FAFAFA"/>
    </linearGradient>
    <linearGradient id="{inv_bg}" gradientUnits="userSpaceOnUse" x1="{x:g}" y1="{y:g}" x2="{x+TILE_W:g}" y2="{y:g}">
      <stop offset="0" stop-color="#FAFAFA"/><stop offset="1" stop-color="#050505"/>
    </linearGradient>"""
        return definition, f"url(#{bg})", f"url(#{inv_bg})"
    if kind == "checker":
        definition = f"""
    <pattern id="{bg}" patternUnits="userSpaceOnUse" width="36" height="36">
      <rect width="36" height="36" fill="#F4F4F4"/><rect width="18" height="18" fill="#111"/>
      <rect x="18" y="18" width="18" height="18" fill="#111"/>
    </pattern>
    <pattern id="{inv_bg}" patternUnits="userSpaceOnUse" width="36" height="36">
      <rect width="36" height="36" fill="#111"/><rect width="18" height="18" fill="#F4F4F4"/>
      <rect x="18" y="18" width="18" height="18" fill="#F4F4F4"/>
    </pattern>"""
        return definition, f"url(#{bg})", f"url(#{inv_bg})"
    if kind == "dots":
        definition = f"""
    <pattern id="{bg}" patternUnits="userSpaceOnUse" width="12" height="12">
      <rect width="12" height="12" fill="#F8F8F8"/><circle cx="3" cy="3" r="1.5" fill="#111"/>
      <circle cx="9" cy="9" r="1.5" fill="#111"/>
    </pattern>
    <pattern id="{inv_bg}" patternUnits="userSpaceOnUse" width="12" height="12">
      <rect width="12" height="12" fill="#111"/><circle cx="3" cy="3" r="1.5" fill="#F8F8F8"/>
      <circle cx="9" cy="9" r="1.5" fill="#F8F8F8"/>
    </pattern>"""
        return definition, f"url(#{bg})", f"url(#{inv_bg})"
    if kind == "split":
        definition = f"""
    <linearGradient id="{bg}" gradientUnits="userSpaceOnUse" x1="{x:g}" y1="{y:g}" x2="{x+TILE_W:g}" y2="{y:g}">
      <stop offset="0.499" stop-color="#171717"/><stop offset="0.501" stop-color="#ECECEC"/>
    </linearGradient>
    <linearGradient id="{inv_bg}" gradientUnits="userSpaceOnUse" x1="{x:g}" y1="{y:g}" x2="{x+TILE_W:g}" y2="{y:g}">
      <stop offset="0.499" stop-color="#E8E8E8"/><stop offset="0.501" stop-color="#131313"/>
    </linearGradient>"""
        return definition, f"url(#{bg})", f"url(#{inv_bg})"
    if kind == "color-split":
        definition = f"""
    <linearGradient id="{bg}" gradientUnits="userSpaceOnUse" x1="{x:g}" y1="{y:g}" x2="{x+TILE_W:g}" y2="{y:g}">
      <stop offset="0.499" stop-color="#FF4668"/><stop offset="0.501" stop-color="#2879F2"/>
    </linearGradient>
    <linearGradient id="{inv_bg}" gradientUnits="userSpaceOnUse" x1="{x:g}" y1="{y:g}" x2="{x+TILE_W:g}" y2="{y:g}">
      <stop offset="0.499" stop-color="#00B997"/><stop offset="0.501" stop-color="#D7860D"/>
    </linearGradient>"""
        return definition, f"url(#{bg})", f"url(#{inv_bg})"
    return "", "", ""


def background_function(kind: str, color: RGB | None = None) -> ColorAt:
    if kind == "gradient":
        return lambda x, _y: (x / TILE_W,) * 3
    if kind == "checker":
        return lambda x, y: (0.067, 0.067, 0.067) if (int(x / 36) + int(y / 36)) % 2 == 0 else (0.957,) * 3
    if kind == "dots":
        def dots(x: float, y: float) -> RGB:
            local_x, local_y = x % 12, y % 12
            dark = (local_x - 3) ** 2 + (local_y - 3) ** 2 <= 2.25 or (local_x - 9) ** 2 + (local_y - 9) ** 2 <= 2.25
            return (0.067,) * 3 if dark else (0.973,) * 3
        return dots
    if kind == "split":
        return lambda x, _y: (0.09,) * 3 if x < TILE_W / 2 else (0.91,) * 3
    if kind == "color-split":
        return lambda x, _y: (1.0, 0.275, 0.408) if x < TILE_W / 2 else (0.157, 0.475, 0.949)
    if kind == "dark-ui":
        return lambda _x, _y: (0.09, 0.106, 0.141)
    if kind == "light-ui":
        return lambda _x, _y: (0.933, 0.945, 0.961)
    assert color is not None
    return lambda _x, _y: color


def white_clip_path(index: int, background: ColorAt, x0: float, y0: float) -> str:
    pieces: list[str] = []
    rows = math.ceil(TILE_H / SAMPLE_CELL)
    columns = math.ceil(TILE_W / SAMPLE_CELL)
    for row in range(rows):
        y = row * SAMPLE_CELL
        run_start: int | None = None
        for column in range(columns + 1):
            white = False
            if column < columns:
                sample_x = min(TILE_W - 0.01, column * SAMPLE_CELL + SAMPLE_CELL / 2)
                sample_y = min(TILE_H - 0.01, y + SAMPLE_CELL / 2)
                white = best_endpoint(background(sample_x, sample_y)) == (1.0, 1.0, 1.0)
            if white and run_start is None:
                run_start = column
            if not white and run_start is not None:
                left = x0 + run_start * SAMPLE_CELL
                right = x0 + min(column * SAMPLE_CELL, TILE_W)
                pieces.append(f"M{left:.1f},{y0+y:.1f}h{right-left:.1f}v{SAMPLE_CELL:.1f}h-{right-left:.1f}z")
                run_start = None
    return " ".join(pieces)


def tile_svg(index: int, tile: dict[str, object], x: float, y: float,
             outline_width: float = PREFERRED_OUTLINE,
             interior_mode: str = "smart") -> tuple[str, str]:
    kind = str(tile["kind"])
    color = tile.get("color")
    bg_fn = background_function(kind, color if isinstance(color, tuple) else None)
    definitions, bg_fill, inverted_fill = tile_defs(index, kind, x, y)
    if kind == "solid":
        bg_fill = rgb_hex(color)  # type: ignore[arg-type]
        inverted_fill = rgb_hex(invert(color))  # type: ignore[arg-type]
    elif kind == "dark-ui":
        bg_fill, inverted_fill = "#171B24", "#E8E4DB"
    elif kind == "light-ui":
        bg_fill, inverted_fill = "#EEF1F5", "#110E0A"
    white_clip = white_clip_path(index, bg_fn, x, y)
    clip_id = f"white-edge-{index}"
    if white_clip:
        definitions += f'\n    <clipPath id="{clip_id}" clipPathUnits="userSpaceOnUse"><path d="{white_clip}"/></clipPath>'
    path = path_data(source_arrow_points(), DEMO_SCALE, x + TILE_W / 2, y + TILE_H / 2)
    tile_outline = float(tile["outline_width"]) if "outline_width" in tile else outline_width
    stroke_width = tile_outline * 2.0 * DEMO_SCALE
    fill = inverted_fill
    if interior_mode == "adaptive":
        # The binary interior is generated with the same local endpoint rule.
        fill = "#000000"
    body = f'<path d="{path}" fill="{fill}"'
    if interior_mode == "adaptive":
        body += f' /><path d="{path}" fill="#FFFFFF" clip-path="url(#{clip_id})"'
    if tile_outline > 0:
        body += f' stroke="#000000" stroke-width="{stroke_width:.2f}" stroke-linejoin="round" stroke-linecap="round" paint-order="stroke fill"'
    body += ' />'
    if interior_mode == "adaptive":
        # The endpoint overlay above should not acquire a second fill/stroke;
        # rebuild it explicitly to keep the SVG semantics unambiguous.
        body = f'<path d="{path}" fill="#000000"' + (f' stroke="#000000" stroke-width="{stroke_width:.2f}" stroke-linejoin="round" stroke-linecap="round" paint-order="stroke fill"' if tile_outline > 0 else '') + ' />'
        body += f'<path d="{path}" fill="#FFFFFF" clip-path="url(#{clip_id})" />'
    if tile_outline > 0 and white_clip:
        body += f'<path d="{path}" fill="none" stroke="#FFFFFF" stroke-width="{stroke_width:.2f}" stroke-linejoin="round" stroke-linecap="round" clip-path="url(#{clip_id})" />'
    group = f'\n    <g id="tile-{index}" data-background="{tile["name"]}" data-cursor="one" data-outline-width="{tile_outline:g}">{body}</g>'
    return definitions, f'<rect x="{x:g}" y="{y:g}" width="{TILE_W}" height="{TILE_H}" fill="{bg_fill}" />{group}'


def make_svg(title: str, description: str, tiles: list[dict[str, object]], columns: int,
             outline_width: float = PREFERRED_OUTLINE, mode: str = "smart") -> str:
    rows = math.ceil(len(tiles) / columns)
    width, height = columns * TILE_W, rows * TILE_H
    defs: list[str] = []
    content: list[str] = []
    for index, tile in enumerate(tiles):
        x, y = (index % columns) * TILE_W, (index // columns) * TILE_H
        tile_def, tile_content = tile_svg(index, tile, x, y, outline_width, mode)
        defs.append(tile_def)
        content.append(tile_content)
    return f'''<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}" role="img" aria-labelledby="title desc">
  <title id="title">{title}</title>
  <desc id="desc">{description}</desc>
  <defs>{''.join(defs)}
  </defs>
  {''.join(content)}
</svg>
'''


def showcase_tiles() -> list[dict[str, object]]:
    solids = [
        ("black", (0.0, 0.0, 0.0)),
        ("white", (1.0, 1.0, 1.0)),
        ("medium gray", (128 / 255, 128 / 255, 128 / 255)),
        ("red", (1.0, 0.0, 0.0)),
        ("green", (0.0, 1.0, 0.0)),
        ("blue", (0.0, 0.0, 1.0)),
        ("cyan", (0.0, 1.0, 1.0)),
        ("magenta", (1.0, 0.0, 1.0)),
        ("yellow", (1.0, 1.0, 0.0)),
    ]
    return [{"name": name, "kind": "solid", "color": color} for name, color in solids] + [
        {"name": "grayscale gradient", "kind": "gradient"},
        {"name": "checkerboard", "kind": "checker"},
        {"name": "fine black-white dots", "kind": "dots"},
        {"name": "split light-dark", "kind": "split"},
        {"name": "dark interface", "kind": "dark-ui"},
        {"name": "light interface", "kind": "light-ui"},
        {"name": "split color field", "kind": "color-split"},
    ]


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--output-dir", type=Path, default=Path("assets"))
    args = parser.parse_args()
    args.output_dir.mkdir(parents=True, exist_ok=True)
    (args.output_dir / "adaptive-cursor-showcase.svg").write_text(make_svg(
        "Adaptive Cursor Smart Contrast illustration",
        "A 4 by 4 grid of equal background tiles, each containing one centered Minimal cursor. The interior is the exact encoded RGB complement and the perimeter is a local pure black or white decision.",
        showcase_tiles(), GRID_COLUMNS, PREFERRED_OUTLINE, "smart"))
    thickness_tiles = [
        {"name": f"{width:g} logical pixels", "kind": "solid", "color": (128 / 255,) * 3, "outline_width": width}
        for width in (0.0, 1.0, 2.0, 4.0)
    ]
    (args.output_dir / "adaptive-cursor-thickness.svg").write_text(make_svg(
        "Adaptive Cursor perimeter thickness illustration",
        "Four equal medium-gray tiles show the same centered Minimal cursor with zero, one, two, and four logical pixels of locally adaptive perimeter thickness.",
        thickness_tiles, 4, PREFERRED_OUTLINE, "smart"))
    mode_tiles = [
        {"name": "native baseline", "kind": "solid", "color": (128 / 255,) * 3},
        {"name": "Windows inversion", "kind": "solid", "color": (128 / 255,) * 3},
        {"name": "adaptive black-white", "kind": "solid", "color": (128 / 255,) * 3},
        {"name": "minimum contrast", "kind": "solid", "color": (128 / 255,) * 3},
        {"name": "Hybrid", "kind": "solid", "color": (128 / 255,) * 3},
        {"name": "Smart Contrast", "kind": "split"},
    ]
    svg = make_svg(
        "Adaptive Cursor rendering mode illustration",
        "Six equal tiles compare the native baseline, exact RGB inversion, binary adaptive, minimum contrast, Hybrid, and Smart Contrast concepts using the same Minimal geometry.",
        mode_tiles, 3, PREFERRED_OUTLINE, "smart")
    # Replace the mode interiors with the actual mode-specific colors for the
    # uniform gray comparison while retaining the same local-edge construction.
    gray = (128 / 255,) * 3
    candidate = invert(gray)
    corrected = minimum_corrected(gray, candidate)
    replacements = {
        'data-background="native baseline"': '#111111',
        'data-background="Windows inversion"': rgb_hex(candidate),
        'data-background="adaptive black-white"': rgb_hex(best_endpoint(gray)),
        'data-background="minimum contrast"': rgb_hex(corrected),
        'data-background="Hybrid"': rgb_hex(best_endpoint(gray)),
    }
    # Mode-specific fill is easiest and deterministic by regenerating a small
    # dedicated SVG with the normal tile machinery, then applying exact fill
    # values to the first five cursor groups only.
    for marker, fill in replacements.items():
        start = svg.find(marker)
        if start >= 0:
            path_start = svg.find('<path d="', start)
            fill_start = svg.find('fill="', path_start) + len('fill="')
            fill_end = svg.find('"', fill_start)
            svg = svg[:fill_start] + fill + svg[fill_end:]
    (args.output_dir / "adaptive-cursor-modes.svg").write_text(svg)


if __name__ == "__main__":
    main()
