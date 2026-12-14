/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// The detailed car for the hi-res renderer: an open-wheel stunt car, built in code
// (render/gpu/model_builder.h). The wheels are separate, so they can spin.

#ifndef _RENDER_CAR_MODEL_H_
#define _RENDER_CAR_MODEL_H_

#include <vector>
#include "render/gpu/model_builder.h"

struct CarModel
{
	std::vector<ModelVertex> body;
	std::vector<ModelVertex> frontWheel, rearWheel;	// centred, the axle along x, the outside at +x
	glm::vec3 wheelCentre[4];							// front left, front right, rear left, rear right
	float wheelRadius[4];
	std::vector<ModelVertex> flame;						// the boost's flames from the exhausts
};

// The car in the drawing's units, standing on y = CAR_GROUND, the front towards +z, its wheels
// where the classic car's are (Car.cpp: the corners of a box VCAR_WIDTH by VCAR_LENGTH)
const float CAR_GROUND = -40.5f;
void BuildCarModel( CarModel &car, bool superLeague );

// A wheel on its own (tyre, rim, brake disc), for the cockpit too
void BuildWheel( ModelBuilder &b, float radius, float width, bool front );

#endif
