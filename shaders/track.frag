// SPDX-License-Identifier: LGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Redbreva
// The track: asphalt with a grain to it, and painted lines and sides with less.
// The vertex colour's alpha says how much grain a surface has (render/gpu/gpu_renderer.cpp).
#version 450
#extension GL_GOOGLE_include_directive : require

layout(location = 0) in vec4 inColour;
layout(location = 1) in vec3 inWorld;
layout(location = 2) in vec3 inNormal;
layout(location = 0) out vec4 outColour;

#include "include/noise.glsl"
#include "include/atmosphere.glsl"
#include "include/lighting.glsl"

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
	outColour = vec4(Hazed(Lit(inColour.rgb * shade, inWorld, inNormal), inWorld), 1.0);
}
