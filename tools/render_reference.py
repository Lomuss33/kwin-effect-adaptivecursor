#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lovro Music
# SPDX-License-Identifier: GPL-2.0-or-later

"""Render an offline visual reference matrix for the cursor shader.

This is deliberately separate from KWin: it validates the deterministic
contrast/color math and produces reviewable evidence without touching the live
compositor. It is not a substitute for nested-KWin or physical acceptance
validation because it does not exercise GL, cursor ownership, output transforms,
or native cursor surfaces.
"""

from pathlib import Path
import math
import sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter

W, H = 240, 170
MODES = [
    ("windows", "Windows inversion", 1),
    ("adaptive", "Adaptive B/W", 2),
    ("minimum", "Minimum contrast", 3),
    ("hybrid", "Hybrid + outline", 4),
]


def font(size=13):
    try:
        return ImageFont.truetype("DejaVuSans.ttf", size)
    except OSError:
        return ImageFont.load_default()


def srgb_to_linear(v):
    return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4


def luminance(rgb):
    return sum(srgb_to_linear(c) * w for c, w in zip(rgb, (0.2126, 0.7152, 0.0722)))


def contrast(a, b):
    lo, hi = sorted((a, b))
    return (hi + 0.05) / (lo + 0.05)


def best_bw(rgb):
    lum = luminance(rgb)
    return (0.0, 0.0, 0.0) if contrast(lum, 0.0) >= contrast(lum, 1.0) else (1.0, 1.0, 1.0)


def minimum_contrast_color(background, candidate, target=4.5, softness=0.15):
    """Mirror the bounded 10-step GLSL solver in adaptivecursor.frag."""
    target = max(1.0, min(21.0, target))
    bg_lum = luminance(background)
    if contrast(bg_lum, luminance(candidate)) >= target:
        return candidate

    endpoint = best_bw(background)
    endpoint_ratio = contrast(bg_lum, luminance(endpoint))
    if endpoint_ratio < target:
        return endpoint

    solved_target = min(endpoint_ratio, target + max(0.0, min(1.0, softness)) * 0.01)
    low, high = 0.0, 1.0
    for _ in range(10):
        middle = (low + high) * 0.5
        trial = tuple(candidate[i] * (1.0 - middle) + endpoint[i] * middle for i in range(3))
        if contrast(bg_lum, luminance(trial)) >= solved_target:
            high = middle
        else:
            low = middle
    return tuple(candidate[i] * (1.0 - high) + endpoint[i] * high for i in range(3))


def cursor_color(rgb, mode):
    inverted = tuple(1.0 - c for c in rgb)
    if mode == 1:
        return inverted
    if mode == 2:
        return best_bw(rgb)
    if mode == 3:
        return minimum_contrast_color(rgb, inverted)
    if contrast(luminance(rgb), luminance(inverted)) >= 4.5:
        return inverted
    return best_bw(rgb)


def background(kind):
    image = Image.new("RGB", (W, H), "#808080")
    px = image.load()
    for y in range(H):
        for x in range(W):
            if kind == "gradient":
                v = x / max(1, W - 1)
                px[x, y] = tuple(round(255 * v) for _ in range(3))
            elif kind == "saturated":
                band = (x * 6) // W
                colors = [(255, 0, 0), (255, 255, 0), (0, 255, 0), (0, 255, 255), (0, 0, 255), (255, 0, 255)]
                px[x, y] = colors[min(5, band)]
            elif kind == "checkerboard":
                v = 245 if ((x // 8) + (y // 8)) % 2 else 25
                px[x, y] = (v, v, v)
            elif kind == "photo-like":
                # A deterministic photographic-looking mix of sky, foliage and
                # warm foreground. The purpose is texture, not realism.
                sky = max(0.0, 1.0 - y / H)
                wave = 0.5 + 0.5 * math.sin(x / 17.0 + y / 31.0)
                if y < H * 0.48:
                    px[x, y] = (round(35 + 80 * sky), round(80 + 120 * sky), round(145 + 90 * sky))
                else:
                    px[x, y] = (round(20 + 45 * wave), round(55 + 80 * wave), round(20 + 35 * wave))
            elif kind == "busy":
                px[x, y] = ((x * 17 + y * 9) % 255, (x * 5 + y * 23) % 255, (x * 31 + y * 3) % 255)
            elif kind == "light-ui":
                px[x, y] = (248, 248, 248) if y < 35 else ((232, 236, 242) if (y // 18) % 2 else (255, 255, 255))
            elif kind == "dark-ui":
                px[x, y] = (30, 32, 36) if y < 35 else ((48, 52, 60) if (y // 18) % 2 else (38, 41, 47))
            else:
                px[x, y] = (128, 128, 128)
    return image


def arrow_mask(size=46):
    mask = Image.new("L", (size, size + 8), 0)
    d = ImageDraw.Draw(mask)
    d.polygon([(4, 3), (4, 39), (14, 29), (22, 48), (29, 45), (20, 26), (35, 26)], fill=255)
    return mask.filter(ImageFilter.GaussianBlur(0.35))


def ibeam_mask():
    mask = Image.new("L", (42, 52), 0)
    d = ImageDraw.Draw(mask)
    d.line((21, 4, 21, 48), fill=255, width=4)
    d.line((8, 5, 34, 5), fill=255, width=4)
    d.line((8, 47, 34, 47), fill=255, width=4)
    return mask.filter(ImageFilter.GaussianBlur(0.35))


def composite_cell(image, mask, x, y, mode):
    alpha = mask.load()
    bg = image.load()
    outline = mask.filter(ImageFilter.MaxFilter(7))
    oa = outline.load()
    for yy in range(mask.height):
        for xx in range(mask.width):
            ix, iy = x + xx, y + yy
            if not (0 <= ix < W and 0 <= iy < H):
                continue
            b = tuple(c / 255.0 for c in bg[ix, iy])
            a = alpha[xx, yy] / 255.0
            if mode == 4 and oa[xx, yy] > alpha[xx, yy]:
                ring = (oa[xx, yy] - alpha[xx, yy]) / 255.0
                outline_rgb = (255, 255, 255) if luminance(b) < 0.18 else (0, 0, 0)
                old = bg[ix, iy]
                bg[ix, iy] = tuple(round((outline_rgb[i] * ring + old[i] * (1 - ring))) for i in range(3))
            if a > 0:
                c = tuple(round(v * 255) for v in cursor_color(b, mode))
                old = bg[ix, iy]
                bg[ix, iy] = tuple(round(c[i] * a + old[i] * (1 - a)) for i in range(3))


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "visual-evidence/reference")
    out.mkdir(parents=True, exist_ok=True)
    kinds = ["gradient", "saturated", "checkerboard", "photo-like", "busy", "light-ui", "dark-ui"]
    canvas = Image.new("RGB", (W * len(MODES), H * len(kinds)), "white")
    f = font()
    for row, kind in enumerate(kinds):
        for col, (name, title, mode) in enumerate(MODES):
            cell = background(kind)
            d = ImageDraw.Draw(cell)
            d.rectangle((0, 0, W - 1, 20), fill=(0, 0, 0, 90))
            d.text((5, 4), f"{kind} / {title}", fill="white", font=f)
            composite_cell(cell, arrow_mask(), W // 2 - 20, H // 2 - 15, mode)
            # Include an I-beam beside the arrow to exercise a second native
            # cursor silhouette in the same offline review sheet.
            composite_cell(cell, ibeam_mask(), W - 55, H // 2 - 22, mode)
            canvas.paste(cell, (col * W, row * H))
    canvas.save(out / "cursor-contrast-reference-matrix.png")
    for name, title, mode in MODES:
        cell = background("gradient")
        composite_cell(cell, arrow_mask(), W // 2 - 20, H // 2 - 15, mode)
        cell.save(out / f"{name}-gradient.png")
    print(f"wrote {len(MODES) + 1} reference images to {out}")


if __name__ == "__main__":
    main()
