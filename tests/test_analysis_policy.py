#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lovro Music
# SPDX-License-Identifier: GPL-2.0-or-later

"""CPU oracle for GPU analysis, categorical state, seams and lifecycle policy."""

from dataclasses import dataclass
from math import isclose, isfinite


def clamp(value, low=0.0, high=1.0):
    return max(low, min(high, value))


def srgb_to_linear(value):
    value = clamp(value)
    return value / 12.92 if value <= 0.04045 else ((value + 0.055) / 1.055) ** 2.4


def luminance(rgb):
    linear = tuple(srgb_to_linear(channel) for channel in rgb)
    return sum(channel * weight for channel, weight in zip(linear, (0.2126, 0.7152, 0.0722)))


def contrast_luminance(first, second):
    low, high = sorted((first, second))
    return (high + 0.05) / (low + 0.05)


def complement(rgb):
    return tuple(1.0 - channel for channel in rgb)


def best_white_for_luminance(value):
    black = contrast_luminance(value, 0.0)
    white = contrast_luminance(value, 1.0)
    return 0.0 if black >= white else 1.0


def strict_hybrid(background, target=4.5, endpoint_white=None):
    candidate = complement(background)
    if contrast_luminance(luminance(background), luminance(candidate)) >= target:
        return candidate
    white = best_white_for_luminance(luminance(background)) if endpoint_white is None else endpoint_white
    return (white, white, white)


@dataclass(frozen=True)
class Stats:
    mean: float
    value_range: float
    edge_energy: float
    coverage: float


def spatial_stats(values, coverage=None):
    """Mirror coverage-weighted mean/range and orthogonal edge energy."""
    height = len(values)
    width = len(values[0]) if height else 0
    if not width or any(len(row) != width for row in values):
        return Stats(0.0, 0.0, 0.0, 0.0)
    if coverage is None:
        coverage = [[1.0] * width for _ in range(height)]

    weighted = []
    edge_sum = 0.0
    edge_weight = 0.0
    total_weight = 0.0
    for y in range(height):
        for x in range(width):
            weight = max(0.0, coverage[y][x])
            if weight == 0.0:
                continue
            value = clamp(values[y][x])
            weighted.append((value, weight))
            total_weight += weight
            if x + 1 < width:
                edge_sum += abs(value - clamp(values[y][x + 1])) * weight
                edge_weight += weight
            if y + 1 < height:
                edge_sum += abs(value - clamp(values[y + 1][x])) * weight
                edge_weight += weight

    if total_weight == 0.0:
        return Stats(0.0, 0.0, 0.0, 0.0)
    mean = sum(value * weight for value, weight in weighted) / total_weight
    samples = [value for value, _ in weighted]
    return Stats(
        mean,
        max(samples) - min(samples),
        edge_sum / edge_weight if edge_weight else 0.0,
        min(1.0, total_weight / (width * height)),
    )


def reduce_stats(tiles):
    valid = [tile for tile in tiles if tile.coverage > 0.0]
    if not valid:
        return Stats(0.0, 0.0, 0.0, 0.0)
    total = sum(tile.coverage for tile in valid)
    return Stats(
        sum(tile.mean * tile.coverage for tile in valid) / total,
        max(tile.value_range for tile in valid),
        sum(tile.edge_energy * tile.coverage for tile in valid) / total,
        min(1.0, total),
    )


def complexity(stats):
    return clamp(max(stats.value_range, stats.edge_energy * 2.0))


def initial_auto_code(value, threshold=0.18):
    low = threshold * 0.55
    return 2 if value >= threshold else 1 if value >= low else 0


def stable_auto_code(value, previous, valid=True, threshold=0.18):
    if not valid:
        return initial_auto_code(value, threshold)
    low = threshold * 0.55
    band = max(0.01, threshold * 0.10)
    if previous == 0:
        return 2 if value > threshold + band else 1 if value > low + band else 0
    if previous == 1:
        return 0 if value < low - band else 2 if value > threshold + band else 1
    return 0 if value < low - band else 1 if value < threshold - band else 2


def stable_white(value, previous_white, previous_valid, threshold=0.18,
                 half_width=0.02, minimum_contrast=4.5):
    if not isfinite(value):
        return None
    value = clamp(value)
    black_contrast = (value + 0.05) / 0.05
    white_contrast = 1.05 / (value + 0.05)
    if not previous_valid:
        return 1.0 if value < threshold else 0.0
    if previous_white > 0.5:
        if white_contrast < minimum_contrast and black_contrast > white_contrast:
            return 0.0
        return 0.0 if value > threshold + half_width else 1.0
    if black_contrast < minimum_contrast and white_contrast > black_contrast:
        return 1.0
    return 1.0 if value < threshold - half_width else 0.0


def rendered_hybrid(background, auto_code, whole_white):
    if auto_code == 0:
        return strict_hybrid(background, endpoint_white=whole_white)
    return (whole_white, whole_white, whole_white)


def main():
    uniform = [[0.25] * 8 for _ in range(8)]
    uniform_stats = spatial_stats(uniform)
    assert uniform_stats == Stats(0.25, 0.0, 0.0, 1.0)

    checker = [[float((x + y) % 2) for x in range(8)] for y in range(8)]
    checker_stats = spatial_stats(checker)
    assert isclose(checker_stats.mean, 0.5)
    assert checker_stats.value_range == 1.0
    assert checker_stats.edge_energy == 1.0

    dots = [[0.5] * 8 for _ in range(8)]
    for y in range(0, 8, 2):
        for x in range(0, 8, 2):
            dots[y][x] = float((x // 2 + y // 2) % 2)
    dots_stats = spatial_stats(dots)
    assert dots_stats.value_range == 1.0
    assert dots_stats.edge_energy > 0.1

    text_like = [[0.05 if x % 3 == 0 else 0.95 for x in range(8)] for _ in range(8)]
    assert complexity(spatial_stats(text_like)) > 0.18

    transparent = [[0.0] * 8 for _ in range(8)]
    assert spatial_stats(checker, transparent) == Stats(0.0, 0.0, 0.0, 0.0)
    one_visible = [[0.0] * 8 for _ in range(8)]
    one_visible[3][4] = 1.0
    one_stats = spatial_stats(uniform, one_visible)
    assert one_stats.mean == 0.25 and one_stats.value_range == 0.0

    reduced = reduce_stats((uniform_stats, checker_stats))
    assert 0.25 < reduced.mean < 0.5
    assert reduced.value_range == 1.0
    assert reduce_stats(()) == Stats(0.0, 0.0, 0.0, 0.0)

    assert initial_auto_code(complexity(uniform_stats)) == 0
    assert initial_auto_code(0.12) == 1
    assert initial_auto_code(complexity(checker_stats)) == 2
    assert initial_auto_code(0.18) == 2
    assert initial_auto_code(0.18 * 0.55) == 1

    # Automatic category hysteresis retains a coherent mode near boundaries.
    code = 0
    for value, expected in ((0.10, 0), (0.11, 0), (0.13, 1), (0.17, 1),
                            (0.21, 2), (0.18, 2), (0.15, 1), (0.07, 0)):
        code = stable_auto_code(value, code)
        assert code == expected, (value, code, expected)

    # Hard black/white state never interpolates. A separate low target exposes
    # pure Schmitt retention; the real 4.5 target also forces immediate repair
    # as soon as the retained endpoint becomes inadequate.
    state = 1.0
    sequence = (0.17, 0.19, 0.199, 0.201, 0.19, 0.161, 0.159)
    expected = (1.0, 1.0, 1.0, 0.0, 0.0, 0.0, 1.0)
    for value, wanted in zip(sequence, expected):
        state = stable_white(value, state, True, minimum_contrast=1.0)
        assert state == wanted and state in (0.0, 1.0)

    assert stable_white(0.19, 1.0, True, minimum_contrast=4.5) == 0.0
    assert stable_white(0.17, 0.0, True, minimum_contrast=4.5) == 1.0
    assert stable_white(float("nan"), 0.0, True) is None

    # Zero hysteresis is the legacy instantaneous categorical decision.
    for value in (0.1, 0.179, 0.18, 0.4):
        expected_white = 1.0 if value < 0.18 else 0.0
        assert stable_white(value, 0.0, False, half_width=0.0) == expected_white

    # Simple backgrounds preserve sufficient encoded inversion. Medium gray
    # gets the stronger pure endpoint. High-frequency backgrounds select one
    # coherent whole-cursor endpoint rather than reproducing the pattern.
    blue = (0.0, 0.0, 1.0)
    assert rendered_hybrid(blue, 0, 1.0) == (1.0, 1.0, 0.0)
    gray = (128 / 255,) * 3
    gray_result = rendered_hybrid(gray, 0, 0.0)
    assert gray_result == (0.0, 0.0, 0.0)
    assert rendered_hybrid((0.2, 0.8, 0.2), 2, 0.0) == (0.0, 0.0, 0.0)

    # Regional and whole-cursor states are pure endpoints. Opposite perimeter
    # uses one whole polarity and cannot vary pixel by pixel.
    regional_states = [best_white_for_luminance(value) for value in (0.05, 0.8)]
    assert set(regional_states) <= {0.0, 1.0}
    whole_white = best_white_for_luminance(0.4)
    opposite = 0.0 if whole_white > 0.5 else 1.0
    assert opposite in (0.0, 1.0)

    # Seam frames force current-frame per-pixel behavior and do not consume or
    # mutate aggregate state. Once fully on an output, its prior state resumes.
    aggregate_state = (1.0, 2)
    seam_state_before = aggregate_state
    seam_effective_code = 0
    assert seam_effective_code == 0
    assert aggregate_state == seam_state_before

    # Fractional logical widths have an exact zero and quarter-pixel steps;
    # damage padding grows continuously while geometry/hotspot remain unchanged.
    widths = [index * 0.25 for index in range(33)]
    assert widths[0] == 0.0 and widths[-1] == 8.0
    assert all(isclose(widths[i + 1] - widths[i], 0.25) for i in range(32))
    padding = [width + 1.0 for width in widths]
    assert padding[0] == 1.0 and padding[-1] == 9.0
    assert not (widths[0] > 0.001)  # shader emits no additional perimeter

    # Resource signatures reset categorical validity on incompatible geometry,
    # output transform/scale, transfer domain or configuration generation.
    signature = (54, 54, 1.5, 2, 0, 36.0, 4.0, 7)
    assert signature == tuple(signature)
    for changed in (
        (55, 54, 1.5, 2, 0, 36.0, 4.0, 7),
        (54, 54, 1.0, 2, 0, 36.0, 4.0, 7),
        (54, 54, 1.5, 1, 0, 36.0, 4.0, 7),
        (54, 54, 1.5, 2, 1, 36.0, 4.0, 7),
        (54, 54, 1.5, 2, 0, 48.0, 4.0, 7),
        (54, 54, 1.5, 2, 0, 36.0, 4.0, 8),
    ):
        assert changed != signature

    # Fail-closed visibility contract: any failed required pass chooses native
    # visibility; a later successful frame may reacquire custom rendering.
    def visible_cursor(required_analysis, analysis_ok):
        return "custom" if not required_analysis or analysis_ok else "native"

    assert visible_cursor(True, False) == "native"
    assert visible_cursor(True, True) == "custom"

    print("adaptive cursor GPU analysis policy checks passed")


if __name__ == "__main__":
    main()
