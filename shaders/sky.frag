// SPDX-License-Identifier: LGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Redbreva
// The sky in the direction each pixel looks: deep blue overhead, hazy at the horizon, the sun
// and its glow, and clouds drifting on a layer high above the track.
#version 450
#extension GL_GOOGLE_include_directive : require

layout(location = 0) in vec2 inClip;
layout(location = 0) out vec4 outColour;

#include "include/noise.glsl"
#include "include/atmosphere.glsl"

const float CLOUD_HEIGHT = 30000.0;			// above the camera (a track cube is 4096 units across)
const vec2 WIND = vec2(90.0, 35.0);			// units a second

void main()
{
	vec4 p = clipToDirection * vec4(inClip, 0.5, 1.0);
	vec3 direction = normalize(p.xyz / p.w);
	float height = dot(direction, up.xyz);

	// Haze at the horizon, deepening to blue overhead
	vec3 colour = mix(HorizonColour(direction), zenith.rgb, pow(clamp(height, 0.0, 1.0), 0.5));

	// Clouds, where the direction meets the cloud layer, thinning and fading into the haze towards the horizon
	if (height > 0.0)
	{
		float distance = CLOUD_HEIGHT / height;
		vec2 at = (direction * distance).xz + WIND * zenith.a;
		vec3 q = vec3(at, 0.0);
		float footprint = length(fwidth(at));
		float shape = Detail(q, 1.0 / 14000.0, footprint) * 0.5 + Detail(q, 1.0 / 5000.0, footprint) * 0.28
					+ Detail(q, 1.0 / 1700.0, footprint) * 0.14 + Detail(q, 1.0 / 600.0, footprint) * 0.08;
		float cover = smoothstep(0.52, 0.72, shape);
		// lit from above: thicker parts are greyer underneath
		vec3 cloud = mix(vec3(1.0, 0.99, 0.97), vec3(0.72, 0.75, 0.82), smoothstep(0.6, 0.85, shape));
		float far = 1.0 - exp(-distance / 260000.0);
		cloud = mix(cloud, HorizonColour(direction), far);
		colour = mix(colour, cloud, cover * 0.92 * smoothstep(0.0, 0.08, height));
	}

	// The sun and its glow
	float toSun = max(dot(direction, sun.xyz), 0.0);
	colour += SUN_COLOUR * (0.25 * pow(toSun, 40.0) + 0.35 * pow(toSun, 400.0) + 1.5 * smoothstep(0.99955, 0.9998, toSun));

	outColour = vec4(colour, 1.0);
}
