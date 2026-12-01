#version 140
// SPDX-FileCopyrightText: 2026 Lovro Music
// SPDX-License-Identifier: GPL-2.0-or-later


in vec2 position;
in vec2 texcoord;

uniform mat4 modelViewProjectionMatrix;
uniform mat4 cursorTextureMatrix;
uniform mat4 backgroundTextureMatrix;
uniform mat4 localStateTextureMatrix;
uniform vec2 cursorUvScale;
uniform vec2 cursorUvOffset;
uniform vec2 stateUvScale;
uniform vec2 stateUvOffset;

out vec2 cursorUv;
out vec2 backgroundUv;
out vec2 localStateUv;

void main()
{
    gl_Position = modelViewProjectionMatrix * vec4(position, 0.0, 1.0);

    // texcoord is top-left logical space over the copied source rectangle.
    // First map it into the full logical cursor rectangle, then let KWin's
    // texture matrix account for the QImage upload's content transform.
    vec2 logicalCursorUv = texcoord * cursorUvScale + cursorUvOffset;
    cursorUv = (cursorTextureMatrix * vec4(logicalCursorUv, 0.0, 1.0)).xy;

    // An allocated FBO texture and an uploaded QImage do not necessarily have
    // the same OpenGL Y orientation. Never apply an unverified global flip;
    // each texture supplies its own transform.
    backgroundUv = (backgroundTextureMatrix * vec4(texcoord, 0.0, 1.0)).xy;

    // State is aligned to the full padded cursor rectangle, not the visible
    // output crop. This prevents tile phase changes at clipping boundaries.
    vec2 logicalStateUv = texcoord * stateUvScale + stateUvOffset;
    localStateUv = (localStateTextureMatrix * vec4(logicalStateUv, 0.0, 1.0)).xy;
}
