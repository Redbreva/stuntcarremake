/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// The cockpit for the hi-res renderer, in 3D, built in code (render/gpu/model_builder.h). It is
// seen from the driver's eye, at the origin, looking along +z with +y up and +x to the right,
// and laid out like the classic cockpit picture (Car.cpp, DrawCockpit): the frame round the
// view, the engine and its exhausts ahead, the front wheels at the lower corners, the dashboard.

#ifndef _RENDER_COCKPIT_MODEL_H_
#define _RENDER_COCKPIT_MODEL_H_

#include <vector>
#include "render/gpu/model_builder.h"

// The dials with needles the game turns: the game's speed (right of the display, inside), the
// engine's revs (left, inside) and the car's height (right, outside)
enum CockpitNeedle { NEEDLE_SPEED, NEEDLE_REVS, NEEDLE_HEIGHT, COCKPIT_NEEDLES };

struct CockpitModel
{
	std::vector<ModelVertex> body;			// everything that doesn't move
	std::vector<ModelVertex> wheel;			// a front wheel: centred, the axle along x, the outside at +x
	std::vector<ModelVertex> arms;			// the right-hand suspension arms, from their pivots at the origin
	glm::vec3 wheelCentre[2];				// left, right
	float wheelRadius;
	glm::vec3 armPivot[2];					// where the arms meet the chassis
	float hubInset;							// from the wheel's centre in to the arms' outer ends
	std::vector<ModelVertex> flame;			// the boost's flames from the exhausts (shaders/flame.frag)
	std::vector<ModelVertex> steering;		// the steering wheel (not its column), about its hub; empty if it doesn't turn
	glm::vec3 steeringCentre;				// its hub
	glm::vec3 steeringAxis;					// along the column, towards the driver: it turns about this
	// The dials' needles, each pointing straight up its dial as built; any may be empty. needleCentre:
	// the dial's middle; needleAxis: towards the driver, it turns about this
	std::vector<ModelVertex> needle[COCKPIT_NEEDLES];
	glm::vec3 needleCentre[COCKPIT_NEEDLES], needleAxis[COCKPIT_NEEDLES];
	glm::vec2 display[2];					// the dashboard display's corners: the instruments texture's 0,0 and 1,1
};

void BuildCockpitModel( CockpitModel &cockpit, bool superLeague );

// The damage lights: a band wrapped round the front of the frame's bottom bar, above the steering
// wheel, in the driver's line of sight. A row for the crack in the frame's top (green, amber, red as it grows, flashing
// near the end) and a row for its holes. For any cockpit, built-in or loaded; shaders/model.frag
// lights them from the damage.
void BuildDamageLights( std::vector<ModelVertex> &out );
const int DAMAGE_LIGHTS = 15, HOLE_LIGHTS = 10;

// The display's texture, in pixels, and where the instruments go on it
const int INSTRUMENTS_WIDTH = 1024, INSTRUMENTS_HEIGHT = 512;	// the main display has the top half

// The lap-time display, left of the rev counter in place of a fourth dial: its middle from that dial's
// place (to the right), its glass's half width and height, where it is in the instruments texture
// (pixels: left, top, right, bottom). The same as in Models/src/build_cockpit.py
const float LAP_SHIFT = -1.6f, LAP_HALF_W = 2.8f, LAP_HALF_H = 1.725f;
const float LAP_TEXTURE[4] = { 40.0f, 256.0f, 456.0f, 512.0f };

#endif
