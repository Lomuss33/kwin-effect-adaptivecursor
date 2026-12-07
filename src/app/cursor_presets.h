/*
    SPDX-FileCopyrightText: 2026 Lovro Music
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <cmath>
#include <optional>

namespace AdaptiveCursorApp
{

inline constexpr int ExactInversionPresetIndex = 0;
inline constexpr int MaximumContrastPresetIndex = 1;
inline constexpr int AdaptiveRecommendedPresetIndex = 2;
inline constexpr int MinimalPresetIndex = 3;
inline constexpr int CustomPresetIndex = 4;
inline constexpr int UltimateAdaptivePresetIndex = 5;
inline constexpr int SmartContrastPresetIndex = 6;

struct CursorSettingsState {
    int preset = AdaptiveRecommendedPresetIndex;
    int geometryMode = 0;
    int renderMode = 4;
    int outlineStyle = 0;
    double outlineWidth = 1.0;
    int decisionGranularity = 3;
    double minimumContrast = 4.5;
    double transitionSoftness = 0.15;
    double inversionStrength = 1.0;
    double adaptiveThreshold = 0.18;
    double adaptiveSoftness = 0.08;
    double regionalRadius = 6.0;
    double decisionHysteresis = 0.02;
    double automaticComplexityThreshold = 0.18;

    [[nodiscard]] bool equals(const CursorSettingsState &other) const
    {
        const auto near = [](double a, double b) {
            return std::abs(a - b) < 0.0005;
        };
        return preset == other.preset
            && geometryMode == other.geometryMode
            && renderMode == other.renderMode
            && outlineStyle == other.outlineStyle
            && near(outlineWidth, other.outlineWidth)
            && decisionGranularity == other.decisionGranularity
            && near(minimumContrast, other.minimumContrast)
            && near(transitionSoftness, other.transitionSoftness)
            && near(inversionStrength, other.inversionStrength)
            && near(adaptiveThreshold, other.adaptiveThreshold)
            && near(adaptiveSoftness, other.adaptiveSoftness)
            && near(regionalRadius, other.regionalRadius)
            && near(decisionHysteresis, other.decisionHysteresis)
            && near(automaticComplexityThreshold, other.automaticComplexityThreshold);
    }
};

inline std::optional<CursorSettingsState> namedPresetState(int presetIndex)
{
    switch (presetIndex) {
    case ExactInversionPresetIndex:
        return CursorSettingsState{
            ExactInversionPresetIndex, 0, 1, 4, 0.0, 0, 3.0, 0.08, 1.0, 0.18, 0.08, 6.0, 0.0, 0.18};
    case MaximumContrastPresetIndex:
        return CursorSettingsState{
            MaximumContrastPresetIndex, 0, 2, 3, 2.0, 0, 7.0, 0.15, 1.0, 0.18, 0.06, 6.0, 0.02, 0.18};
    case AdaptiveRecommendedPresetIndex:
        return CursorSettingsState{
            AdaptiveRecommendedPresetIndex, 0, 4, 0, 1.0, 3, 4.5, 0.15, 1.0, 0.18, 0.08, 6.0, 0.02, 0.18};
    case MinimalPresetIndex:
        return CursorSettingsState{
            MinimalPresetIndex, 1, 3, 0, 1.0, 1, 3.0, 0.12, 0.90, 0.18, 0.10, 5.0, 0.02, 0.18};
    case UltimateAdaptivePresetIndex:
        return CursorSettingsState{
            UltimateAdaptivePresetIndex, 1, 4, 5, 1.0, 3, 4.5, 0.0, 1.0, 0.18, 0.0, 6.0, 0.02, 0.18};
    case SmartContrastPresetIndex:
        return CursorSettingsState{
            SmartContrastPresetIndex, 1, 1, 7, 1.0, 1, 4.5, 0.0, 1.0, 0.18, 0.0, 3.0, 0.02, 0.18};
    default:
        return std::nullopt;
    }
}

inline CursorSettingsState compactRecommendedState()
{
    return CursorSettingsState{
        CustomPresetIndex, 1, 1, 7, 2.0, 1, 4.5, 0.0, 1.0, 0.18, 0.0, 3.0, 0.02, 0.18};
}

inline CursorSettingsState nativePassthroughState()
{
    return CursorSettingsState{
        CustomPresetIndex, 0, 0, 4, 0.0, 0, 4.5, 0.15, 1.0, 0.18, 0.08, 6.0, 0.0, 0.18};
}

inline bool isCompactRecommended(const CursorSettingsState &s)
{
    return s.equals(compactRecommendedState());
}

inline bool isNativePassthrough(const CursorSettingsState &s)
{
    return s.renderMode == 0;
}

} // namespace AdaptiveCursorApp
