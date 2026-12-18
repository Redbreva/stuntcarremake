// SPDX-License-Identifier: LGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Redbreva
// Sparks and dust (render/gpu/particles.cpp), on flat shapes facing the camera. The normal carries
// where on the shape a point is instead of a normal: x across (-1 to 1), y along or up (-1 to 1),
// z which: below 0 a spark, 2 a shadow under a car, otherwise a dust cloud and its own number (0 to
// 1) for its billows.
//   Sparks: a streak, hot at its head, added to what's behind it (vertex colour: already faded).
//   Dust: a soft round cloud, billowing, lit from above, laid over what's behind it.
//   Shadow: soft and dark, darkest in the middle, lying on the road under a car (gpu_renderer.cpp,
//   ContactShadows), laid over it.
#version 450
#extension GL_GOOGLE_include_directive : require

layout(location = 0) in vec4 inColour;
layout(location = 1) in vec3 inWorld;
layout(location = 2) in vec3 inNormal;
layout(location = 0) out vec4 outColour;

#include "include/noise.glsl"
#include "include/atmosphere.glsl"

void main()
{
	vec2 at = inNormal.xy;
	if (inNormal.z < 0.0)
	{
		float across = 1.0 - at.x * at.x;				// bright along its middle
		float along = clamp(1.0 - (at.y + 1.0) * 0.5, 0.0, 1.0);	// hot at the head (y -1), fading to the tail
		float amount = across * across * (0.25 + 0.75 * along);
		outColour = vec4(inColour.rgb * inColour.a * amount, 1.0);
		return;
	}

	if (inNormal.z > 1.5)
	{
		float shade = 1.0 - smoothstep(0.2, 1.0, length(at));
		outColour = vec4(0.0, 0.0, 0.0, shade * shade * inColour.a);
		return;
	}

	float seed = inNormal.z;
	float r = length(at);
	float billows = Noise(vec3(at * 1.7 + seed * 37.0, seed * 11.0 + zenith.a * 0.35)) * 0.65
				  + Noise(vec3(at * 3.9 - seed * 23.0, seed * 5.0 + zenith.a * 0.6)) * 0.35;
	// round, with a ragged edge where the billows are thin
	float body = smoothstep(1.0, 0.25, r + (0.5 - billows) * 0.9);
	float alpha = clamp(body * (0.25 + 1.1 * billows), 0.0, 1.0) * inColour.a;
	if (alpha < 0.004)
		discard;
	// lit from above and from the sun's side; shaded underneath
	float light = 0.72 + 0.28 * at.y + 0.12 * (billows - 0.5);
	vec3 colour = inColour.rgb * mix(vec3(0.78, 0.80, 0.86), SUN_COLOUR, light * 0.8) * (0.55 + 0.6 * light);
	outColour = vec4(Hazed(colour, inWorld), alpha);
}
