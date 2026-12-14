// SPDX-License-Identifier: LGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Redbreva
#version 450
#extension GL_GOOGLE_include_directive : require

layout(location = 0) in vec4 inColour;
layout(location = 1) in vec3 inWorld;
layout(location = 0) out vec4 outColour;

#include "include/atmosphere.glsl"

void main()
{
	outColour = vec4(Hazed(inColour.rgb, inWorld), 1.0);
}
