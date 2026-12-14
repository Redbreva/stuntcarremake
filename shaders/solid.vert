// SPDX-License-Identifier: LGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Redbreva
// Solid colour with simple lighting: a sun and ambient light, one normal per face.
#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec4 inColour;

layout(location = 0) out vec4 outColour;
layout(location = 1) out vec3 outWorld;		// the position in the world, for ground.frag

// SDL GPU: a vertex shader's uniform buffers are in set 1
layout(set = 1, binding = 0) uniform Transform
{
	mat4 viewProjection;
	mat4 model;					// the object's place in the world
	vec4 sun;					// towards the sun, in the world
	vec4 light;					// x: ambient, y: sunlight; 1 and 0 for no lighting
};

void main()
{
	vec4 world = model * vec4(inPosition, 1.0);
	vec3 normal = normalize(mat3(model) * inNormal);
	// Faces are lit from either side: the track's faces don't all wind the same way
	float lit = light.x + light.y * abs(dot(normal, sun.xyz));
	outColour = vec4(inColour.rgb * lit, inColour.a);
	outWorld = world.xyz;
	gl_Position = viewProjection * world;
}
