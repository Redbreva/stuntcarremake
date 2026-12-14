// SPDX-License-Identifier: LGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Redbreva
// The track: asphalt with a grain to it, and painted lines and sides with less.
// The vertex colour's alpha says how much grain a surface has (render/gpu/gpu_renderer.cpp).
#version 450

layout(location = 0) in vec4 inColour;
layout(location = 1) in vec3 inWorld;
layout(location = 0) out vec4 outColour;

// Value noise: smooth random values, about one change per unit
float Hash( vec3 p )
{
	p = fract(p * 0.3183099 + 0.1);
	p *= 17.0;
	return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

float Noise( vec3 p )
{
	vec3 i = floor(p), f = fract(p);
	vec3 u = f * f * (3.0 - 2.0 * f);
	return mix(mix(mix(Hash(i), Hash(i + vec3(1, 0, 0)), u.x), mix(Hash(i + vec3(0, 1, 0)), Hash(i + vec3(1, 1, 0)), u.x), u.y),
			   mix(mix(Hash(i + vec3(0, 0, 1)), Hash(i + vec3(1, 0, 1)), u.x), mix(Hash(i + vec3(0, 1, 1)), Hash(i + vec3(1, 1, 1)), u.x), u.y), u.z);
}

// Noise at a frequency (changes per world unit), faded to its average (0.5) where it would be
// finer than the pixels can show: footprint is how much of the world one pixel covers.
// Without this, fine detail far away shimmers as the camera moves.
float Detail( vec3 p, float frequency, float footprint )
{
	float keep = clamp(1.5 - 2.0 * frequency * footprint, 0.0, 1.0);
	return mix(0.5, Noise(p * frequency), keep);
}

void main()
{
	float footprint = length(fwidth(inWorld));
	float grain = inColour.a;

	// Wear: wide soft patches, a little lighter or darker
	float wear = Detail(inWorld, 1.0 / 900.0, footprint) * 0.6 + Detail(inWorld, 1.0 / 160.0, footprint) * 0.4;
	// Stones in the asphalt: fine grit, with some lighter flecks and darker pits
	float grit = Detail(inWorld, 1.0 / 2.2, footprint) * 0.55 + Detail(inWorld, 1.0 / 0.9, footprint) * 0.45;
	float flecks = smoothstep(0.66, 0.78, Detail(inWorld + vec3(31.0), 1.0 / 1.6, footprint));
	float pits = smoothstep(0.7, 0.82, Detail(inWorld + vec3(77.0), 1.0 / 1.8, footprint));

	float shade = 1.0 + grain * (0.14 * (wear - 0.5) + 0.28 * (grit - 0.5) + 0.16 * flecks - 0.14 * pits);
	outColour = vec4(inColour.rgb * shade, 1.0);
}
