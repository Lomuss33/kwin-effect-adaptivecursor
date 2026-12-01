#version 140
// SPDX-FileCopyrightText: 2026 Lovro Music
// SPDX-License-Identifier: GPL-2.0-or-later


in vec2 analysisUv;
out vec4 fragColor;

uniform sampler2D backgroundSampler;
uniform sampler2D localStatsSampler;
uniform sampler2D previousLocalStateSampler;
uniform mat4 backgroundTextureMatrix;
uniform mat4 localStatsTextureMatrix;
uniform mat4 previousLocalStateTextureMatrix;
uniform vec2 fullToBackgroundScale;
uniform vec2 fullToBackgroundOffset;
uniform float adaptiveThreshold;
uniform float decisionHysteresis;
uniform float minimumContrast;
uniform int backgroundEncoding;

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

void main()
{
    vec2 previousUv = (previousLocalStateTextureMatrix * vec4(analysisUv, 0.0, 1.0)).xy;
    vec4 previous = texture2D(previousLocalStateSampler, previousUv);

    vec2 logicalBackgroundUv = analysisUv * fullToBackgroundScale + fullToBackgroundOffset;
    if (outsideUnit(logicalBackgroundUv)) {
        fragColor = previous;
        return;
    }

    vec2 backgroundUv = (backgroundTextureMatrix * vec4(logicalBackgroundUv, 0.0, 1.0)).xy;
    vec3 encoded = texture2D(backgroundSampler, backgroundUv).rgb;
    vec3 linear = vec3(encodedToLinear(encoded.r),
                       encodedToLinear(encoded.g),
                       encodedToLinear(encoded.b));
    float pixelLuminance = dot(linear, vec3(0.2126, 0.7152, 0.0722));

    vec2 statsUv = (localStatsTextureMatrix * vec4(analysisUv, 0.0, 1.0)).xy;
    vec4 stats = texture2D(localStatsSampler, statsUv);
    float regionalLuminance = stats.a > 0.0001 ? stats.r : pixelLuminance;

    float pixelWhite = stableWhiteDecision(pixelLuminance, previous.r, previous.a);
    float regionalWhite = stableWhiteDecision(regionalLuminance, previous.g, previous.a);
    float complexity = clamp(max(stats.g, stats.b * 2.0), 0.0, 1.0);
    fragColor = vec4(pixelWhite, regionalWhite, complexity, 1.0);
}
