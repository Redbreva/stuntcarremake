// SPDX-License-Identifier: LGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Redbreva
// Solid colour: a position and a colour per vertex, one matrix for the whole draw.
#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec4 inColour;

layout(location = 0) out vec4 outColour;

// SDL GPU: a vertex shader's uniform buffers are in set 1
layout(set = 1, binding = 0) uniform Transform
{
	mat4 viewProjection;
};

void main()
{
	outColour = inColour;
	gl_Position = viewProjection * vec4(inPosition, 1.0);
}
