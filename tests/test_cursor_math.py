#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lovro Music
# SPDX-License-Identifier: GPL-2.0-or-later

"""Dependency-free reference checks for adaptive cursor color and alpha math."""

from math import isclose


CORE_ALPHA_CUTOFF = 0.035
OUTLINE_SEED_CUTOFF = 0.12


def clamp01(value):
    return max(0.0, min(1.0, value))


def inv(rgb):
    return tuple(clamp01(1.0 - value) for value in rgb)


def mix(first, second, amount):
    return tuple(first[i] * (1.0 - amount) + second[i] * amount for i in range(3))


def srgb_to_linear(value):
    value = clamp01(value)
    return value / 12.92 if value <= 0.04045 else ((value + 0.055) / 1.055) ** 2.4


def luminance(rgb, already_linear=False):
    linear = rgb if already_linear else tuple(srgb_to_linear(c) for c in rgb)
    return sum(a * b for a, b in zip(linear, (0.2126, 0.7152, 0.0722)))


def contrast_luminance(first, second):
    a, b = sorted((first, second))
    return (b + 0.05) / (a + 0.05)


def contrast(first, second):
    return contrast_luminance(luminance(first), luminance(second))


def best_black_or_white(rgb):
    black = (0.0, 0.0, 0.0)
    white = (1.0, 1.0, 1.0)
    return black if contrast(rgb, black) >= contrast(rgb, white) else white


def minimum_contrast_color(background, candidate, target=4.5, softness=0.15):
    """Mirror the bounded GLSL solver and return (color, interpolation)."""
    target = max(1.0, min(21.0, target))
    if contrast(background, candidate) >= target:
        return candidate, 0.0

    endpoint = best_black_or_white(background)
    endpoint_ratio = contrast(background, endpoint)
    if endpoint_ratio < target:
        return endpoint, 1.0

    solved_target = min(endpoint_ratio, target + clamp01(softness) * 0.01)
    low, high = 0.0, 1.0
    for _ in range(10):
        middle = (low + high) * 0.5
        trial = mix(candidate, endpoint, middle)
        if contrast(background, trial) >= solved_target:
            high = middle
        else:
            low = middle
    return mix(candidate, endpoint, high), high


def corrected_inversion(background, strength=1.0, target=4.5, softness=0.15):
    candidate = mix(background, inv(background), clamp01(strength))
    return minimum_contrast_color(background, candidate, target, softness)


def hybrid_high_contrast(background, strength=1.0, target=4.5):
    """Strict Hybrid: sufficient complement or a pure strongest endpoint."""
    candidate = mix(background, inv(background), clamp01(strength))
    target = max(1.0, min(21.0, target))
    return candidate if contrast(background, candidate) >= target else best_black_or_white(background)


def binary_black_or_white(background):
    return best_black_or_white(background)


def opposite_perimeter(interior):
    return best_black_or_white(interior)


def rgb_complement_perimeter(interior):
    return inv(interior)


def local_adaptive_perimeter(background):
    return best_black_or_white(background)


def core_alpha(alpha):
    return alpha if alpha >= CORE_ALPHA_CUTOFF else 0.0


def outline_seed_alpha(alpha):
    return alpha if alpha >= OUTLINE_SEED_CUTOFF else 0.0


def premultiplied(color, alpha):
    return tuple(channel * alpha for channel in color) + (alpha,)


def source_over(top, bottom):
    return tuple(top[i] + bottom[i] * (1.0 - top[3]) for i in range(4))


def assert_rgb_close(actual, expected, tolerance=1e-9):
    assert all(isclose(a, b, abs_tol=tolerance) for a, b in zip(actual, expected)), (
        actual,
        expected,
    )


def main():
    # Windows mode at full strength is an exact encoded-RGB complement. These
    # are equality checks rather than approximate luminance-domain checks.
    exact_vectors = {
        (0.0, 0.0, 0.0): (1.0, 1.0, 1.0),
        (1.0, 1.0, 1.0): (0.0, 0.0, 0.0),
        (1.0, 0.0, 0.0): (0.0, 1.0, 1.0),
        (0.0, 1.0, 0.0): (1.0, 0.0, 1.0),
        (0.0, 0.0, 1.0): (1.0, 1.0, 0.0),
        (1.0, 1.0, 0.0): (0.0, 0.0, 1.0),
        (0.0, 1.0, 1.0): (1.0, 0.0, 0.0),
        (1.0, 0.0, 1.0): (0.0, 1.0, 0.0),
        (245 / 255, 245 / 255, 245 / 255): (10 / 255, 10 / 255, 10 / 255),
    }
    for background, expected in exact_vectors.items():
        assert_rgb_close(inv(background), expected)

    # Complements that already pass remain bit-for-bit unchanged. Blue/yellow
    # is a useful saturated case; off-white/dark is a useful UI case.
    for background in ((0.0, 0.0, 1.0), (245 / 255,) * 3, (0.0, 0.0, 0.0)):
        candidate = inv(background)
        assert contrast(background, candidate) >= 4.5
        corrected, amount = minimum_contrast_color(background, candidate)
        assert corrected == candidate
        assert amount == 0.0

    # Deficient complements are moved only as far as necessary toward the
    # attainable endpoint. The immediately preceding bisection interval must
    # still fail the requested target (allowing the tiny configured margin).
    for background in (
        (128 / 255,) * 3,
        (1.0, 0.0, 0.0),
        (0.0, 1.0, 0.0),
        (0.0, 1.0, 1.0),
        (1.0, 0.0, 1.0),
    ):
        candidate = inv(background)
        assert contrast(background, candidate) < 4.5
        corrected, amount = minimum_contrast_color(background, candidate)
        assert 0.0 < amount <= 1.0
        assert contrast(background, corrected) >= 4.5
        previous = max(0.0, amount - 1.0 / 1024.0)
        assert contrast(background, mix(candidate, best_black_or_white(background), previous)) < 4.502

    # A target can be unattainable even though 4.5:1 is always attainable from
    # black or white. In that case the strongest endpoint is returned honestly.
    middle = (0.46, 0.46, 0.46)
    corrected, amount = minimum_contrast_color(middle, inv(middle), target=12.0)
    assert corrected == best_black_or_white(middle)
    assert amount == 1.0
    assert contrast(middle, corrected) < 12.0

    # Validation happens after inversion-strength processing. A partial
    # candidate that passes is preserved; a deficient one is corrected.
    dark = (0.0, 0.0, 0.0)
    partial, amount = corrected_inversion(dark, strength=0.5)
    assert partial == (0.5, 0.5, 0.5)
    assert amount == 0.0
    gray = (0.5, 0.5, 0.5)
    partial, amount = corrected_inversion(gray, strength=0.25)
    assert contrast(gray, partial) >= 4.5
    assert amount > 0.0

    # Preferred Hybrid is not the mode-3 bisection solver. A sufficient exact
    # complement remains exact; a deficient complement jumps directly to the
    # strongest pure endpoint without an intermediate gray correction.
    for background in ((0.0, 0.0, 1.0), (245 / 255,) * 3, (0.0, 0.0, 0.0)):
        candidate = inv(background)
        assert contrast(background, candidate) >= 4.5
        assert hybrid_high_contrast(background) == candidate

    deficient_backgrounds = (
        (128 / 255,) * 3,
        (1.0, 0.0, 0.0),
        (0.0, 1.0, 0.0),
        (0.0, 1.0, 1.0),
        (1.0, 0.0, 1.0),
    )
    for background in deficient_backgrounds:
        candidate = inv(background)
        assert contrast(background, candidate) < 4.5
        hybrid = hybrid_high_contrast(background)
        assert hybrid == best_black_or_white(background)
        assert hybrid in ((0.0, 0.0, 0.0), (1.0, 1.0, 1.0))

    medium_gray = (128 / 255,) * 3
    assert inv(medium_gray) == (127 / 255,) * 3
    assert hybrid_high_contrast(medium_gray) == (0.0, 0.0, 0.0)

    # Across a deterministic RGB lattice, Hybrid has only two legal outcomes:
    # the strength-adjusted complement itself or one pure endpoint.
    for red in (0.0, 0.25, 0.5, 0.75, 1.0):
        for green in (0.0, 0.5, 1.0):
            for blue in (0.0, 0.5, 1.0):
                background = (red, green, blue)
                candidate = inv(background)
                hybrid = hybrid_high_contrast(background)
                assert hybrid == candidate or hybrid in (
                    (0.0, 0.0, 0.0),
                    (1.0, 1.0, 1.0),
                )

    # Binary mode never uses inversion-strength mixing and therefore cannot
    # emit a gray transition between black and white.
    for value in (0.0, 0.1, 0.18, 0.25, 0.5, 0.75, 1.0):
        binary = binary_black_or_white((value, value, value))
        assert binary in ((0.0, 0.0, 0.0), (1.0, 1.0, 1.0))

    # Perimeter algorithms are independent from geometry/interior selection.
    assert opposite_perimeter((1.0, 1.0, 1.0)) == (0.0, 0.0, 0.0)
    assert opposite_perimeter((0.0, 0.0, 0.0)) == (1.0, 1.0, 1.0)
    assert opposite_perimeter((0.9, 0.8, 0.7)) == (0.0, 0.0, 0.0)
    assert opposite_perimeter((0.1, 0.1, 0.1)) == (1.0, 1.0, 1.0)
    for interior, expected in exact_vectors.items():
        assert_rgb_close(rgb_complement_perimeter(interior), expected)

    # Smart Contrast keeps exact inversion in the body while each local edge
    # region chooses only a pure endpoint from its own background luminance.
    assert inv(medium_gray) == (127 / 255,) * 3
    assert local_adaptive_perimeter(medium_gray) == (0.0, 0.0, 0.0)
    split_background = ((0.02, 0.02, 0.02), (0.95, 0.95, 0.95))
    assert tuple(local_adaptive_perimeter(region) for region in split_background) == (
        (1.0, 1.0, 1.0),
        (0.0, 0.0, 0.0),
    )
    for background in exact_vectors:
        assert_rgb_close(inv(background), exact_vectors[background])
        assert local_adaptive_perimeter(background) in (
            (0.0, 0.0, 0.0),
            (1.0, 1.0, 1.0),
        )

    # GL sRGB textures are decoded by sampling and must not be decoded again.
    encoded_mid = luminance((0.5, 0.5, 0.5))
    already_linear_mid = luminance((0.5, 0.5, 0.5), already_linear=True)
    assert encoded_mid < already_linear_mid
    assert isclose(already_linear_mid, 0.5, abs_tol=1e-12)

    # Faint shadow tails cannot become a core or seed an outline. Stronger AA
    # remains source alpha, and source-over stays premultiplied.
    assert core_alpha(0.034) == 0.0
    assert core_alpha(0.035) == 0.035
    assert outline_seed_alpha(0.119) == 0.0
    assert outline_seed_alpha(0.12) == 0.12
    core = premultiplied((0.0, 0.0, 0.0), 0.25)
    outline = premultiplied((1.0, 1.0, 1.0), 0.8)
    combined = source_over(core, outline)
    assert_rgb_close(combined, (0.6, 0.6, 0.6, 0.85))

    print("adaptive cursor math checks passed")


if __name__ == "__main__":
    main()
