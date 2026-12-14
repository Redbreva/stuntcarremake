// SPDX-License-Identifier: LGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Redbreva
#version 450

layout(location = 0) in vec4 inColour;
layout(location = 1) in vec3 inWorld;
layout(location = 0) out vec4 outColour;

void main()
{
	outColour = inColour;
}
