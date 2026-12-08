#version 140
// SPDX-FileCopyrightText: 2026 Lovro Music
// SPDX-License-Identifier: GPL-2.0-or-later


in vec2 cursorUv;
in vec2 backgroundUv;
in vec2 localStateUv;

out vec4 fragColor;

uniform sampler2D cursorSampler;
uniform sampler2D backgroundSampler;
uniform sampler2D localStateSampler;
uniform sampler2D globalStateSampler;
uniform mat4 globalStateTextureMatrix;
uniform vec2 cursorTexelSize;
uniform float outlineRadius;
uniform int outlineStyle;
uniform float adaptiveThreshold;
uniform float adaptiveSoftness;
uniform int renderMode;
uniform float minimumContrast;
uniform float transitionSoftness;
uniform float inversionStrength;
uniform int backgroundEncoding;
uniform int decisionGranularity;
uniform int analysisAvailable;
uniform int forcePerPixel;

// Ignore only genuinely faint shadow tails for the interior, and require a
// stronger alpha before a pixel can seed outward outline dilation. Correct UV
// mapping is the primary protection against bulk; these thresholds keep a
// native drop shadow from turning into a bright halo while retaining ordinary
// antialiasing.
const float fragmentAlphaCutoff = 0.002;
const float coreAlphaCutoff = 0.035;
const float outlineSeedCutoff = 0.12;
const int modeWindowsInverted = 1;
const int modeAdaptiveBlackWhite = 2;
const int modeMinimumContrast = 3;
const int modeHybrid = 4;
const int granularityPerPixel = 0;
const int granularityRegional = 1;
const int granularityWholeCursor = 2;
const int granularityAutomatic = 3;

const vec2 directions[8] = vec2[8](
    vec2(1.0, 0.0),
    vec2(-1.0, 0.0),
    vec2(0.0, 1.0),
    vec2(0.0, -1.0),
    vec2(0.70710678, 0.70710678),
    vec2(-0.70710678, 0.70710678),
    vec2(0.70710678, -0.70710678),
    vec2(-0.70710678, -0.70710678)
);

bool outsideCursor(vec2 uv)
{
    return any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)));
}

float rawCursorAlpha(vec2 uv)
{
    // Padding belongs to the output quad, not to the native cursor image.
    // Clamping here would smear an opaque edge texel through that padding.
    if (outsideCursor(uv)) {
        return 0.0;
    }
    return texture2D(cursorSampler, uv).a;
}

float coreAlphaAt(vec2 uv)
{
    float alpha = rawCursorAlpha(uv);
    return alpha >= coreAlphaCutoff ? alpha : 0.0;
}

float outlineSeedAlphaAt(vec2 uv)
{
    float alpha = rawCursorAlpha(uv);
    return alpha >= outlineSeedCutoff ? alpha : 0.0;
}

float dilatedAlpha(vec2 uv, float radius)
{
    radius = clamp(radius, 0.0, 8.0);
    if (radius <= 0.001) {
        return 0.0;
    }

    float result = outlineSeedAlphaAt(uv);
    // Integer logical offsets fill a continuous disk through the validated
    // 0..8 range. The exact-radius directional samples preserve useful
    // subpixel coverage for fractional widths such as 0.25 and 1.5. The loops
    // have fixed compile-time bounds and cursorTexelSize is logical, not DPR.
    for (int y = -8; y <= 8; ++y) {
        for (int x = -8; x <= 8; ++x) {
            vec2 logicalOffset = vec2(float(x), float(y));
            float distanceFromCore = length(logicalOffset);
            if (distanceFromCore > 0.0 && distanceFromCore <= radius + 0.001) {
                result = max(result,
                             outlineSeedAlphaAt(uv + logicalOffset * cursorTexelSize));
            }
        }
    }
    for (int i = 0; i < 8; ++i) {
        result = max(result,
                     outlineSeedAlphaAt(uv + directions[i] * cursorTexelSize * radius));
    }
    return result;
}

float encodedToLinear(float value)
{
    value = clamp(value, 0.0, 1.0);
    if (backgroundEncoding == 1) { // already linear, including GL sRGB decode
        return value;
    }
    if (backgroundEncoding == 2) { // gamma 2.2
        return pow(value, 2.2);
    }
    if (backgroundEncoding == 3) { // BT.1886 approximation for SDR
        return pow(value, 2.4);
    }
    if (backgroundEncoding == 4) { // normalized SMPTE ST 2084/PQ
        const float m1 = 2610.0 / 16384.0;
        const float m2 = 2523.0 / 32.0;
        const float c1 = 3424.0 / 4096.0;
        const float c2 = 2413.0 / 128.0;
        const float c3 = 2392.0 / 128.0;
        float p = pow(value, 1.0 / m2);
        return pow(max(p - c1, 0.0) / max(c2 - c3 * p, 0.0001), 1.0 / m1);
    }
    if (backgroundEncoding == 5) { // HLG: relative display-referred approximation
        const float a = 0.17883277;
        const float b = 0.28466892;
        const float c = 0.55991073;
        return value <= 0.5 ? (value * value / 3.0) : (exp((value - c) / a) + b) / 12.0;
    }

    // Ordinary RGBA8 SDR targets use encoded sRGB samples on the current
    // workstation. Contrast decisions must decode them exactly once.
    return value <= 0.04045 ? value / 12.92 : pow((value + 0.055) / 1.055, 2.4);
}

vec3 toLinear(vec3 encoded)
{
    return vec3(encodedToLinear(encoded.r),
                encodedToLinear(encoded.g),
                encodedToLinear(encoded.b));
}

float luminance(vec3 encoded)
{
    return dot(toLinear(encoded), vec3(0.2126, 0.7152, 0.0722));
}

float contrastRatio(float firstLuminance, float secondLuminance)
{
    return (max(firstLuminance, secondLuminance) + 0.05) /
           (min(firstLuminance, secondLuminance) + 0.05);
}

float colorContrast(vec3 first, vec3 second)
{
    return contrastRatio(luminance(first), luminance(second));
}

vec3 bestBlackOrWhite(vec3 background)
{
    float backgroundLuminance = luminance(background);
    float blackContrast = contrastRatio(backgroundLuminance, 0.0);
    float whiteContrast = contrastRatio(backgroundLuminance, 1.0);
    return blackContrast >= whiteContrast ? vec3(0.0) : vec3(1.0);
}

float bestWhiteDecision(vec3 background)
{
    return bestBlackOrWhite(background).r > 0.5 ? 1.0 : 0.0;
}

int automaticGranularity(vec4 globalState)
{
    return int(clamp(floor(globalState.g * 3.0), 0.0, 2.0));
}

int effectiveDecisionGranularity(vec4 globalState)
{
    if (forcePerPixel != 0 || analysisAvailable == 0) {
        return granularityPerPixel;
    }
    if (decisionGranularity == granularityAutomatic) {
        return globalState.b > 0.5 ? automaticGranularity(globalState)
                                   : granularityPerPixel;
    }
    return clamp(decisionGranularity, granularityPerPixel, granularityWholeCursor);
}

float selectedWhiteDecision(vec3 background, vec4 localState,
                            vec4 globalState, int effectiveGranularity)
{
    float fallback = bestWhiteDecision(background);
    if (analysisAvailable == 0 || forcePerPixel != 0) {
        return fallback;
    }
    if (effectiveGranularity == granularityRegional) {
        return localState.a > 0.5 ? step(0.5, localState.g) : fallback;
    }
    if (effectiveGranularity == granularityWholeCursor) {
        return globalState.b > 0.5 ? step(0.5, globalState.r) : fallback;
    }
    return localState.a > 0.5 ? step(0.5, localState.r) : fallback;
}

vec3 minimallyCorrectedColor(vec3 background, vec3 candidate)
{
    float requested = clamp(minimumContrast, 1.0, 21.0);
    float candidateContrast = colorContrast(background, candidate);
    if (candidateContrast >= requested) {
        // This exact early return is important: valid encoded complements,
        // including all requested RGB/CMY vectors, must not drift.
        return candidate;
    }

    vec3 endpoint = bestBlackOrWhite(background);
    float endpointContrast = colorContrast(background, endpoint);
    if (endpointContrast < requested) {
        // Some configured targets above 4.5:1 are physically unattainable for
        // a given background. Return the best endpoint rather than pretending
        // the target was met.
        return endpoint;
    }

    // A very small safety margin reduces threshold chatter without the old
    // broad smoothstep jump. At the default it is 0.0015 contrast-ratio units,
    // so the result remains effectively the minimum encoded-RGB correction.
    float solvedTarget = min(endpointContrast,
                             requested + clamp(transitionSoftness, 0.0, 1.0) * 0.01);
    float low = 0.0;
    float high = 1.0;
    for (int i = 0; i < 10; ++i) {
        float middle = (low + high) * 0.5;
        vec3 trial = mix(candidate, endpoint, middle);
        if (colorContrast(background, trial) >= solvedTarget) {
            high = middle;
        } else {
            low = middle;
        }
    }
    return mix(candidate, endpoint, high);
}

vec3 hybridHighContrastColor(vec3 background, vec3 candidate, vec3 selectedEndpoint)
{
    float requested = clamp(minimumContrast, 1.0, 21.0);
    if (colorContrast(background, candidate) >= requested) {
        // Preserve the exact strength-adjusted encoded complement whenever it
        // already satisfies the requested contrast.
        return candidate;
    }

    // Preferred Hybrid is deliberately categorical when inversion is weak:
    // jump directly to the stronger pure endpoint. Never interpolate through
    // a low-contrast gray between the complement and black or white.
    return selectedEndpoint;
}

vec3 interiorColor(vec3 background, int effectiveGranularity, vec3 selectedEndpoint)
{
    vec3 inverted = clamp(vec3(1.0) - background, vec3(0.0), vec3(1.0));
    float strength = clamp(inversionStrength, 0.0, 1.0);
    vec3 strengthAdjustedInversion = mix(background, inverted, strength);

    if (renderMode == modeWindowsInverted) {
        // With strength 1 this is the exact encoded-RGB complement.
        return strengthAdjustedInversion;
    }

    if (renderMode == modeAdaptiveBlackWhite) {
        // Binary mode is always a selected pure endpoint. Inversion strength
        // controls inversion modes only and cannot introduce gray here.
        return selectedEndpoint;
    }

    if (renderMode == modeMinimumContrast) {
        // Mode 3 retains the bounded minimum-correction solver for backward
        // compatibility and for users who explicitly prefer minimal change.
        return minimallyCorrectedColor(background, strengthAdjustedInversion);
    }

    if (renderMode == modeHybrid) {
        // Simple/Per-Pixel backgrounds preserve sufficient encoded RGB
        // inversion. Regional and Whole Cursor deliberately select one pure
        // endpoint so fine patterns cannot be reproduced through the core.
        if (effectiveGranularity != granularityPerPixel) {
            return selectedEndpoint;
        }
        return hybridHighContrastColor(background, strengthAdjustedInversion,
                                       selectedEndpoint);
    }

    return background;
}

vec3 thresholdBlackOrWhite(vec3 reference)
{
    float referenceLuminance = luminance(reference);
    float softness = max(adaptiveSoftness, 0.0001);
    float highReference = smoothstep(adaptiveThreshold - softness,
                                     adaptiveThreshold + softness,
                                     referenceLuminance);
    return mix(vec3(1.0), vec3(0.0), highReference);
}

vec3 outlineColor(vec3 background, vec3 interior, vec3 localSelectedEndpoint,
                  float coherentInteriorWhite, float coherentValidity)
{
    // Persisted values: 0 Adaptive, 1 Black, 2 White, 3 Dual, 4 None,
    // 5 Opposite, 6 exact encoded RGB complement, 7 Local Adaptive B/W.
    if (outlineStyle == 1) {
        return vec3(0.0);
    }
    if (outlineStyle == 2) {
        return vec3(1.0);
    }
    if (outlineStyle == 5) {
        // One whole-cursor polarity prevents individual perimeter pixels from
        // following a checkerboard or multicolored Hybrid core. At an output
        // seam aggregate state is intentionally bypassed and the local safe
        // fallback is used for that frame.
        if (coherentValidity > 0.5) {
            return coherentInteriorWhite > 0.5 ? vec3(0.0) : vec3(1.0);
        }
        return bestBlackOrWhite(interior);
    }
    if (outlineStyle == 6) {
        return clamp(vec3(1.0) - interior, vec3(0.0), vec3(1.0));
    }
    if (outlineStyle == 7) {
        // Binary edge color comes from the nearest-filtered categorical local
        // state. The preferred Regional setting spatially groups a few logical
        // pixels and Schmitt hysteresis stabilizes the choice over time, while
        // the actual dilated silhouette remains hard and unsmoothed. At output
        // seams or if analysis is unavailable, selectedWhiteDecision() falls
        // back to the current background sample behind this perimeter pixel.
        return localSelectedEndpoint;
    }

    if (renderMode == modeHybrid) {
        // Legacy Adaptive perimeter remains independently selected against the
        // final Hybrid interior. Opposite and RGB Complement are explicit and
        // handled above rather than being coupled to the interior algorithm.
        return thresholdBlackOrWhite(interior);
    }

    // If Adaptive is manually enabled for modes 1-3, select it against the
    // background. Mode numbering remains stable and perimeter settings remain
    // user-controllable for diagnostic isolation.
    return thresholdBlackOrWhite(background);
}

vec4 sourceOver(vec4 top, vec4 bottom)
{
    return top + bottom * (1.0 - top.a);
}

void main()
{
    float coreAlpha = coreAlphaAt(cursorUv);
    bool hasOutline = outlineStyle != 4 && outlineRadius > 0.001;
    if (!hasOutline && coreAlpha <= fragmentAlphaCutoff) {
        discard;
    }

    vec3 background = texture2D(backgroundSampler,
                                clamp(backgroundUv, vec2(0.0), vec2(1.0))).rgb;

    vec4 localState = vec4(0.0);
    vec4 globalState = vec4(0.0);
    if (analysisAvailable != 0) {
        localState = texture2D(localStateSampler,
                               clamp(localStateUv, vec2(0.0), vec2(1.0)));
        vec2 globalUv = (globalStateTextureMatrix * vec4(vec2(0.5), 0.0, 1.0)).xy;
        globalState = texture2D(globalStateSampler, globalUv);
    }
    int effectiveGranularity = effectiveDecisionGranularity(globalState);
    float selectedWhite = selectedWhiteDecision(background, localState,
                                                globalState, effectiveGranularity);
    vec3 selectedEndpoint = selectedWhite > 0.5 ? vec3(1.0) : vec3(0.0);
    vec3 interior = interiorColor(background, effectiveGranularity, selectedEndpoint);
    vec4 coreLayer = vec4(interior * coreAlpha, coreAlpha);
    vec4 outlineLayer = vec4(0.0);

    float coherentValidity = analysisAvailable != 0 && forcePerPixel == 0
        ? globalState.b : 0.0;
    float coherentInteriorWhite = globalState.r;
    // Opaque interior pixels (coreAlpha >= 0.999) completely occlude any outer
    // stroke under sourceOver(), so skip the 17x17 dilation fetches there.
    if (hasOutline && coreAlpha < 0.999) {
        float outerAlpha = dilatedAlpha(cursorUv, outlineRadius);
        if (outlineStyle == 3) {
            // Black outer stroke, then white inner stroke. Both are below the
            // core so antialiased core pixels blend correctly instead of
            // taking a mutually exclusive shader branch.
            float innerAlpha = dilatedAlpha(cursorUv, max(0.125, outlineRadius * 0.5));
            vec4 blackOuter = vec4(vec3(0.0), outerAlpha);
            vec4 whiteInner = vec4(vec3(1.0) * innerAlpha, innerAlpha);
            outlineLayer = sourceOver(whiteInner, blackOuter);
        } else {
            vec3 edge = outlineColor(background, interior, selectedEndpoint,
                                     coherentInteriorWhite, coherentValidity);
            outlineLayer = vec4(edge * outerAlpha, outerAlpha);
        }
    }

    // Compose the native-mask core over the outline, then let KWin's
    // GL_ONE/GL_ONE_MINUS_SRC_ALPHA blend put this premultiplied result over
    // the already painted screen.
    fragColor = sourceOver(coreLayer, outlineLayer);
    if (fragColor.a <= fragmentAlphaCutoff) {
        discard;
    }
}
