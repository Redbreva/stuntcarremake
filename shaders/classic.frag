// SPDX-License-Identifier: LGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Redbreva
#version 450

layout(location = 0) in vec4 inColour;
layout(location = 1) in vec2 inUv;
layout(location = 0) out vec4 outColour;

layout(set = 2, binding = 0) uniform sampler2D picture;		// plain white when there is no texture

layout(set = 3, binding = 0) uniform Options
{
	vec4 options;		// x: 1 to leave out clear pixels (glAlphaFunc(GL_NOTEQUAL, 0))
};

void main()
{
	outColour = inColour * texture(picture, inUv);
	if (options.x != 0.0 && outColour.a == 0.0)
		discard;
}
