#version 140
// SPDX-FileCopyrightText: 2026 Lovro Music
// SPDX-License-Identifier: GPL-2.0-or-later


in vec2 analysisUv;
out vec4 fragColor;

uniform sampler2D localStatsSampler;
uniform mat4 localStatsTextureMatrix;

const float gridSize = 16.0;

void main()
{
    float weightedMean = 0.0;
    float totalCoverage = 0.0;
    float maximumRange = 0.0;
    float weightedEdges = 0.0;

    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 16; ++x) {
            vec2 logicalUv = (vec2(float(x), float(y)) + vec2(0.5)) / gridSize;
            vec2 sampleUv = (localStatsTextureMatrix * vec4(logicalUv, 0.0, 1.0)).xy;
            vec4 stats = texture2D(localStatsSampler, sampleUv);
            weightedMean += stats.r * stats.a;
            totalCoverage += stats.a;
            maximumRange = max(maximumRange, stats.g);
            weightedEdges += stats.b * stats.a;
        }
    }

    if (totalCoverage <= 0.0001) {
        fragColor = vec4(0.0);
        return;
    }

    fragColor = vec4(clamp(weightedMean / totalCoverage, 0.0, 1.0),
                     clamp(maximumRange, 0.0, 1.0),
                     clamp(weightedEdges / totalCoverage, 0.0, 1.0),
                     clamp(totalCoverage, 0.0, 1.0));
}
