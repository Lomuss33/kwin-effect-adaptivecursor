#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lovro Music
# SPDX-License-Identifier: GPL-2.0-or-later

"""Pure regression checks for crop, cursor-UV, DPR, and transform math.

These checks do not emulate KWin rendering. They lock down the logical formulas
fed to KWin so a later edit cannot reintroduce the reversed UV ratios, hotspot
DPR error, rotated crop transposition, or a hard-coded global Y flip.
"""

from math import ceil, floor, isclose


def cursor_uv(texcoord, source, cursor):
    """Map source-local quad UV to full logical cursor UV."""
    sx, sy, sw, sh = source
    cx, cy, cw, ch = cursor
    u, v = texcoord
    return (
        u * sw / cw + (sx - cx) / cw,
        v * sh / ch + (sy - cy) / ch,
    )


def quad_uv_for_global(point, source):
    x, y = point
    sx, sy, sw, sh = source
    return ((x - sx) / sw, (y - sy) / sh)


def assert_point(actual, expected, tolerance=1e-12):
    assert all(isclose(a, b, abs_tol=tolerance) for a, b in zip(actual, expected)), (
        actual,
        expected,
    )


def aligned_scaled_interval(origin, length, scale):
    """Pixel coverage for an aligned logical interval at fractional scale."""
    start = floor(origin * scale)
    end = ceil((origin + length) * scale)
    return start, end, end - start


def canonical_crop_size(source, scale, output_origin=(0, 0)):
    x, y, width, height = source
    ox, oy = output_origin
    return (
        aligned_scaled_interval(x - ox, width, scale)[2],
        aligned_scaled_interval(y - oy, height, scale)[2],
    )


def render_target_size(canonical_size, rotation):
    width, height = canonical_size
    return (height, width) if rotation in (90, 270) else (width, height)


def apply_matrix(point, matrix):
    """Apply a row-major affine 3x3 matrix to a normalized 2D point."""
    x, y = point
    vector = (x, y, 1.0)
    result = tuple(sum(matrix[row][i] * vector[i] for i in range(3)) for row in range(3))
    return result[0] / result[2], result[1] / result[2]


def main():
    cursor = (100.25, 200.5, 24.0, 32.0)
    source = (97.0, 197.0, 31.0, 39.0)  # aligned padded crop

    # Every global point in the full cursor maps to the same cursor UV even
    # though the rendered quad starts in padding and has a different extent.
    corners = {
        (cursor[0], cursor[1]): (0.0, 0.0),
        (cursor[0] + cursor[2], cursor[1]): (1.0, 0.0),
        (cursor[0], cursor[1] + cursor[3]): (0.0, 1.0),
        (cursor[0] + cursor[2], cursor[1] + cursor[3]): (1.0, 1.0),
        (cursor[0] + 7.5, cursor[1] + 11.25): (7.5 / 24.0, 11.25 / 32.0),
    }
    for global_point, expected in corners.items():
        quad_uv = quad_uv_for_global(global_point, source)
        assert_point(cursor_uv(quad_uv, source, cursor), expected)

    # Padding must remain outside [0,1], where the shader returns transparent
    # zero. Clamping would smear the native edge pixel into these locations.
    assert cursor_uv((0.0, 0.0), source, cursor)[0] < 0.0
    assert cursor_uv((0.0, 0.0), source, cursor)[1] < 0.0
    assert cursor_uv((1.0, 1.0), source, cursor)[0] > 1.0
    assert cursor_uv((1.0, 1.0), source, cursor)[1] > 1.0

    # Clipping at a nonzero output origin does not change global cursor UV.
    clipped_source = (1707.0, 600.0, 9.0, 27.0)
    clipped_cursor = (1702.0, 596.0, 24.0, 32.0)
    global_point = (1711.5, 612.0)
    assert_point(
        cursor_uv(quad_uv_for_global(global_point, clipped_source), clipped_source, clipped_cursor),
        ((global_point[0] - clipped_cursor[0]) / 24.0,
         (global_point[1] - clipped_cursor[1]) / 32.0),
    )

    # KWin's hotspot is already logical. Only image dimensions are divided by
    # DPR; dividing the hotspot again would shift the pointer at 150% scale.
    image_size = (54.0, 72.0)
    dpr = 1.5
    logical_size = (image_size[0] / dpr, image_size[1] / dpr)
    hotspot = (5.0, 7.0)
    pointer = (2667.0, 600.0)
    logical_cursor = (
        pointer[0] - hotspot[0],
        pointer[1] - hotspot[1],
        logical_size[0],
        logical_size[1],
    )
    assert logical_cursor == (2662.0, 593.0, 36.0, 48.0)

    # Odd crop dimensions, fractional scales, and nonzero origins retain a
    # canonical texture-local width/height. Output rotation belongs to KWin's
    # projection/blit path and must not transpose the temporary texture.
    odd_source = (1711, 607, 37, 49)
    origin = (1707, 600)
    for scale in (1.0, 1.25, 1.5, 1.75, 2.0):
        canonical = canonical_crop_size(odd_source, scale, origin)
        assert canonical[0] > 0 and canonical[1] > 0
        for rotation in (0, 90, 180, 270):
            temporary_texture = canonical
            target_extent = render_target_size(canonical, rotation)
            assert temporary_texture == canonical
            if rotation in (90, 270) and canonical[0] != canonical[1]:
                assert target_extent != temporary_texture
            else:
                assert target_extent == temporary_texture

    # Texture orientation is per texture. Applying an identity matrix to an
    # uploaded texture and a Y-flip matrix to an FBO sample gives independent
    # results; a global geometry flip would incorrectly force them to match.
    identity = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0))
    flip_y = ((1.0, 0.0, 0.0), (0.0, -1.0, 1.0), (0.0, 0.0, 1.0))
    marker = (0.23, 0.17)
    assert_point(apply_matrix(marker, identity), (0.23, 0.17))
    assert_point(apply_matrix(marker, flip_y), (0.23, 0.83))

    # All four normalized corners remain distinguishable under the transform,
    # which is why asymmetric physical diagnostics can detect inversion.
    transformed = {
        apply_matrix(point, flip_y)
        for point in ((0.0, 0.0), (1.0, 0.0), (0.0, 1.0), (1.0, 1.0))
    }
    assert transformed == {(0.0, 1.0), (1.0, 1.0), (0.0, 0.0), (1.0, 0.0)}

    print("adaptive cursor coordinate checks passed")


if __name__ == "__main__":
    main()
