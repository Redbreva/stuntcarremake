// SPDX-License-Identifier: LGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Redbreva
// The sky in a direction: deep blue overhead, hazy at the horizon, and clouds drifting on a layer
// high above the track. Used for the sky itself (sky.frag) and for reflections in the cars'
// paint and chrome (model.frag). Include noise.glsl and atmosphere.glsl first.

const float CLOUD_HEIGHT = 30000.0;			// above the camera (a track cube is 4096 units across)
const vec2 WIND = vec2(90.0, 35.0);			// units a second

// blur: at least this much of the cloud layer (units) is averaged into each point, for blurry
// reflections; 0 for the sky as it is
vec3 SkyColour( vec3 direction, float blur )
{
	float height = dot(direction, up.xyz);

	// Haze at the horizon, deepening to blue overhead
	vec3 colour = mix(HorizonColour(direction), zenith.rgb, pow(clamp(height, 0.0, 1.0), 0.5));

	// Clouds, where the direction meets the cloud layer, thinning and fading into the haze towards the horizon
	if (height > 0.0)
	{
		float distance = CLOUD_HEIGHT / height;
		vec2 at = (direction * distance).xz + WIND * zenith.a;
		vec3 q = vec3(at, 0.0);
		float footprint = max(length(fwidth(at)), blur * distance / CLOUD_HEIGHT);
		float shape = Detail(q, 1.0 / 14000.0, footprint) * 0.5 + Detail(q, 1.0 / 5000.0, footprint) * 0.28
					+ Detail(q, 1.0 / 1700.0, footprint) * 0.14 + Detail(q, 1.0 / 600.0, footprint) * 0.08;
		float cover = smoothstep(0.52, 0.72, shape);
		// lit from above: thicker parts are greyer underneath
		vec3 cloud = mix(vec3(1.0, 0.99, 0.97), vec3(0.72, 0.75, 0.82), smoothstep(0.6, 0.85, shape));
		float far = 1.0 - exp(-distance / 260000.0);
		cloud = mix(cloud, HorizonColour(direction), far);
		colour = mix(colour, cloud, cover * 0.92 * smoothstep(0.0, 0.08, height));
	}
	return colour;
}

// The sun and its glow, added to the sky
vec3 SunGlow( vec3 direction )
{
	float toSun = max(dot(direction, sun.xyz), 0.0);
	return SUN_COLOUR * (0.25 * pow(toSun, 40.0) + 0.35 * pow(toSun, 400.0) + 1.5 * smoothstep(0.99955, 0.9998, toSun));
}
