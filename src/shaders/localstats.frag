#version 140
// SPDX-FileCopyrightText: 2026 Lovro Music
// SPDX-License-Identifier: GPL-2.0-or-later


in vec2 analysisUv;
out vec4 fragColor;

uniform sampler2D cursorSampler;
uniform sampler2D backgroundSampler;
uniform mat4 cursorTextureMatrix;
uniform mat4 backgroundTextureMatrix;
uniform vec2 fullToCursorScale;
uniform vec2 fullToCursorOffset;
uniform vec2 fullToBackgroundScale;
uniform vec2 fullToBackgroundOffset;
uniform vec2 logicalPaddedSize;
uniform float regionalRadius;
uniform int backgroundEncoding;

const float coverageCutoff = 0.035;

bool outsideUnit(vec2 uv)
{
    return any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)));
}

float encodedToLinear(float value)
{
    value = clamp(value, 0.0, 1.0);
    if (backgroundEncoding == 1) {
        return value;
    }
    if (backgroundEncoding == 2) {
        return pow(value, 2.2);
    }
    if (backgroundEncoding == 3) {
        return pow(value, 2.4);
    }
    if (backgroundEncoding == 4) {
        const float m1 = 2610.0 / 16384.0;
        const float m2 = 2523.0 / 32.0;
        const float c1 = 3424.0 / 4096.0;
        const float c2 = 2413.0 / 128.0;
        const float c3 = 2392.0 / 128.0;
        float p = pow(value, 1.0 / m2);
        return pow(max(p - c1, 0.0) / max(c2 - c3 * p, 0.0001), 1.0 / m1);
    }
    if (backgroundEncoding == 5) {
        const float a = 0.17883277;
        const float b = 0.28466892;
        const float c = 0.55991073;
        return value <= 0.5 ? (value * value / 3.0)
                            : (exp((value - c) / a) + b) / 12.0;
    }
    return value <= 0.04045 ? value / 12.92
                            : pow((value + 0.055) / 1.055, 2.4);
}

float backgroundLuminance(vec2 fullUv, out float valid)
{
    vec2 logicalUv = fullUv * fullToBackgroundScale + fullToBackgroundOffset;
    if (outsideUnit(logicalUv)) {
        valid = 0.0;
        return 0.0;
    }
    vec2 sampleUv = (backgroundTextureMatrix * vec4(logicalUv, 0.0, 1.0)).xy;
    vec3 encoded = texture2D(backgroundSampler, sampleUv).rgb;
    vec3 linear = vec3(encodedToLinear(encoded.r),
                       encodedToLinear(encoded.g),
                       encodedToLinear(encoded.b));
    valid = 1.0;
    return dot(linear, vec3(0.2126, 0.7152, 0.0722));
}

float cursorCoverage(vec2 fullUv)
{
    vec2 logicalUv = fullUv * fullToCursorScale + fullToCursorOffset;
    if (outsideUnit(logicalUv)) {
        return 0.0;
    }
    vec2 sampleUv = (cursorTextureMatrix * vec4(logicalUv, 0.0, 1.0)).xy;
    float alpha = texture2D(cursorSampler, sampleUv).a;
    return alpha >= coverageCutoff ? alpha : 0.0;
}

void main()
{
    vec2 safeLogicalSize = max(logicalPaddedSize, vec2(1.0));
    vec2 radiusUv = vec2(clamp(regionalRadius, 1.0, 24.0)) / safeLogicalSize;
    vec2 oneLogicalPixel = vec2(1.0) / safeLogicalSize;

    float weightedLuminance = 0.0;
    float totalWeight = 0.0;
    float minimumLuminance = 1.0;
    float maximumLuminance = 0.0;
    float edgeEnergy = 0.0;
    float edgeWeight = 0.0;

    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            vec2 gridOffset = (vec2(float(x), float(y)) - vec2(1.5)) / 1.5;
            vec2 fullUv = analysisUv + gridOffset * radiusUv;
            float valid = 0.0;
            float value = backgroundLuminance(fullUv, valid);
            float weight = cursorCoverage(fullUv) * valid;
            if (weight > 0.0) {
                weightedLuminance += value * weight;
                totalWeight += weight;
                minimumLuminance = min(minimumLuminance, value);
                maximumLuminance = max(maximumLuminance, value);

                float rightValid = 0.0;
                float downValid = 0.0;
                float right = backgroundLuminance(fullUv + vec2(oneLogicalPixel.x, 0.0), rightValid);
                float down = backgroundLuminance(fullUv + vec2(0.0, oneLogicalPixel.y), downValid);
                edgeEnergy += abs(value - right) * weight * rightValid;
                edgeEnergy += abs(value - down) * weight * downValid;
                edgeWeight += weight * (rightValid + downValid);
            }
        }
    }

    if (totalWeight <= 0.0001) {
        fragColor = vec4(0.0);
        return;
    }

    float mean = weightedLuminance / totalWeight;
    float range = maximumLuminance - minimumLuminance;
    float edges = edgeWeight > 0.0001 ? edgeEnergy / edgeWeight : 0.0;
    fragColor = vec4(clamp(mean, 0.0, 1.0),
                     clamp(range, 0.0, 1.0),
                     clamp(edges, 0.0, 1.0),
                     clamp(totalWeight / 16.0, 0.0, 1.0));
}
