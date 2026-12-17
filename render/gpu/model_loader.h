/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// Models made in Blender (or anything else that writes glTF 2.0), loaded in place of the ones
// built in code: Models/car.glb and Models/cockpit.glb, laid out as the workspace's
// plan/blender-models-plan.md and Models/README.md describe. Each returns false, with a message
// saying why, when the file is missing or isn't usable; the caller then builds its own model.

#ifndef _RENDER_MODEL_LOADER_H_
#define _RENDER_MODEL_LOADER_H_

#include "render/gpu/car_model.h"
#include "render/gpu/cockpit_model.h"

#define CAR_MODEL_FILE		"Models/car.glb"
#define COCKPIT_MODEL_FILE	"Models/cockpit.glb"

// The Mac edition's own car, the player's: the same in British Racing Green and yellow, number 44
#define PLAYER_CAR_MODEL_FILE		"Models/car_green.glb"
#define PLAYER_COCKPIT_MODEL_FILE	"Models/cockpit_green.glb"

bool LoadCarModel( const char *path, CarModel &car, bool superLeague );
bool LoadCockpitModel( const char *path, CockpitModel &cockpit, bool superLeague );

#endif
