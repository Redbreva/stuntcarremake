// SPDX-License-Identifier: LGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Redbreva
// The ground: its colour, varied a little with soft value noise so it doesn't look flat.
#version 450

layout(location = 0) in vec4 inColour;
layout(location = 1) in vec3 inWorld;
layout(location = 0) out vec4 outColour;

float Hash( vec2 p )
{
	return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float Noise( vec2 p )
{
	vec2 i = floor(p), f = fract(p);
	vec2 u = f * f * (3.0 - 2.0 * f);
	return mix(mix(Hash(i), Hash(i + vec2(1, 0)), u.x), mix(Hash(i + vec2(0, 1)), Hash(i + vec2(1, 1)), u.x), u.y);
}

void main()
{
	vec2 p = inWorld.xz / 4096.0;			// a track cube is 4096 units across
	float n = 0.6 * Noise(p * 1.3) + 0.3 * Noise(p * 5.1) + 0.1 * Noise(p * 23.0);
	outColour = vec4(inColour.rgb * (0.88 + 0.2 * n), inColour.a);
}
