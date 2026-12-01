#version 140
// SPDX-FileCopyrightText: 2026 Lovro Music
// SPDX-License-Identifier: GPL-2.0-or-later


in vec2 analysisUv;
out vec4 fragColor;

uniform sampler2D globalStatsSampler;
uniform sampler2D previousGlobalStateSampler;
uniform mat4 globalStatsTextureMatrix;
uniform mat4 previousGlobalStateTextureMatrix;
uniform float adaptiveThreshold;
uniform float decisionHysteresis;
uniform float automaticComplexityThreshold;
uniform float minimumContrast;

float stableWhiteDecision(float luminance, float previousWhite, float previousValid)
{
    float threshold = clamp(adaptiveThreshold, 0.10, 0.90);
    float halfWidth = clamp(decisionHysteresis, 0.0, 0.10);
    float blackContrast = (luminance + 0.05) / 0.05;
    float whiteContrast = 1.05 / (luminance + 0.05);
    float requested = clamp(minimumContrast, 1.0, 21.0);

    if (previousValid < 0.5) {
        return luminance < threshold ? 1.0 : 0.0;
    }
    if (previousWhite > 0.5) {
        if (whiteContrast < requested && blackContrast > whiteContrast) {
            return 0.0;
        }
        return luminance > threshold + halfWidth ? 0.0 : 1.0;
    }
    if (blackContrast < requested && whiteContrast > blackContrast) {
        return 1.0;
    }
    return luminance < threshold - halfWidth ? 1.0 : 0.0;
}

float encodeGranularity(float code)
{
    return (code + 0.5) / 3.0;
}

float decodeGranularity(float encoded)
{
    return clamp(floor(encoded * 3.0), 0.0, 2.0);
}

float stableAutomaticGranularity(float complexity, vec4 previous)
{
    float highThreshold = clamp(automaticComplexityThreshold, 0.02, 0.50);
    float lowThreshold = highThreshold * 0.55;
    float band = max(0.01, highThreshold * 0.10);

    if (previous.b < 0.5) {
        return complexity >= highThreshold ? 2.0
             : complexity >= lowThreshold ? 1.0
             : 0.0;
    }

    float prior = decodeGranularity(previous.g);
    if (prior < 0.5) {
        if (complexity > highThreshold + band) {
            return 2.0;
        }
        return complexity > lowThreshold + band ? 1.0 : 0.0;
    }
    if (prior < 1.5) {
        if (complexity < lowThreshold - band) {
            return 0.0;
        }
        return complexity > highThreshold + band ? 2.0 : 1.0;
    }

    if (complexity < lowThreshold - band) {
        return 0.0;
    }
    return complexity < highThreshold - band ? 1.0 : 2.0;
}

void main()
{
    vec2 center = vec2(0.5);
    vec2 statsUv = (globalStatsTextureMatrix * vec4(center, 0.0, 1.0)).xy;
    vec2 previousUv = (previousGlobalStateTextureMatrix * vec4(center, 0.0, 1.0)).xy;
    vec4 stats = texture2D(globalStatsSampler, statsUv);
    vec4 previous = texture2D(previousGlobalStateSampler, previousUv);

    if (stats.a <= 0.0001) {
        fragColor = previous;
        return;
    }

    float complexity = clamp(max(stats.g, stats.b * 2.0), 0.0, 1.0);
    float wholeWhite = stableWhiteDecision(stats.r, previous.r, previous.b);
    float automaticCode = stableAutomaticGranularity(complexity, previous);
    fragColor = vec4(wholeWhite, encodeGranularity(automaticCode), 1.0, complexity);
}
