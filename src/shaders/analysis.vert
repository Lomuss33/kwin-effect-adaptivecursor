#version 140
// SPDX-FileCopyrightText: 2026 Lovro Music
// SPDX-License-Identifier: GPL-2.0-or-later


in vec2 position;
in vec2 texcoord;

out vec2 analysisUv;

void main()
{
    gl_Position = vec4(position, 0.0, 1.0);
    analysisUv = texcoord;
}
