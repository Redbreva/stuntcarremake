// SPDX-License-Identifier: LGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Redbreva
// Everything in the classic picture (render/gpu/classic_gpu.cpp), as OpenGL's fixed pipeline draws it
#version 450

layout(location = 0) in vec4 inPosition;
layout(location = 1) in vec4 inColour;
layout(location = 2) in vec2 inUv;

layout(location = 0) out vec4 outColour;
layout(location = 1) out vec2 outUv;

layout(set = 1, binding = 0) uniform Transform
{
	mat4 toClip;
};

void main()
{
	outColour = inColour;
	outUv = inUv;
	gl_Position = toClip * inPosition;
}
