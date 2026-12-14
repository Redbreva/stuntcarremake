/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// The countryside round a track, for the hi-res renderer: woods, hedgerows, lone trees and a few
// farms, kept well clear of the track. Only to look at: the game doesn't know it's there. (The
// mountains on the horizon are in the sky: shaders/include/sky.glsl.)

#ifndef _RENDER_GPU_SCENERY_H_
#define _RENDER_GPU_SCENERY_H_

#include <vector>
#include <glm/glm.hpp>
#include "render/gpu/model_builder.h"

// A square of the countryside: its triangles are vertices first to first + count, all inside
// the box lo to hi, so that what can't be seen can be skipped
struct SceneryTile
{
	unsigned first, count;
	glm::vec3 lo, hi;
};

// track: points on the track (x, z), close enough together to show its shape; seed: the same
// seed gives the same scenery (the track's number). The vertices are in the world, in tiles.
void BuildScenery( const std::vector<glm::vec2> &track, unsigned seed, std::vector<ModelVertex> &out,
				   std::vector<SceneryTile> &tiles );

#endif
