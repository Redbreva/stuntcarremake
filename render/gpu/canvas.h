/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// Drawing keys, gamepad buttons and text in ordinary memory, and the GPU's copy of the result. The menu's
// panels (render/gpu/panels.h) are made with it: they're drawn again only when they change.

#ifndef _CANVAS_H_
#define _CANVAS_H_

#include <string>
#include "dx_linux.h"		// SDL 3, the way the game needs it

namespace Canvas {

// Places and sizes are in pixels, except in DrawKey. Colours are 0xRRGGBB.

// A rectangle with round corners (radius 0: square) and smooth edges. alpha: how solid, 0 to 1
void Fill( SDL_Surface *to, float x, float y, float w, float h, float radius, unsigned rgb, float alpha = 1.0f );

// A line with round ends, or if it has no length, a ring of this radius
void Line( SDL_Surface *to, float x1, float y1, float x2, float y2, float width, unsigned rgb, float radius = 0 );

// Text with its baseline at y. align: 0 from x, 0.5 centred on x, 1 up to x
void Text( SDL_Surface *to, const char *text, float x, float baseline, float size, float align, unsigned rgb );

// The fonts are kept for the sizes used so far: call this when the size of everything changes
void CloseFonts( void );

// The names that the buttons of the gamepad in use have on them. They begin with *, for DrawKey.
enum PadButton { PAD_BOOST, PAD_BRAKE, PAD_TURN, PAD_ACCELERATE, PAD_BRAKE2, PAD_PAUSE, PAD_TRACKS };
const char *PadName( PadButton button );

// A key with its name on it, 30 high; y is its middle. A name that begins with * is a button or stick
// of the gamepad, which is dark with round ends. Returns where the next thing can go. Places are in
// units of this many pixels; size makes the key smaller.
float DrawKey( SDL_Surface *to, float unit, const char *name, float x, float y, float size = 1 );

// A picture made in memory, and the GPU's copy of it
struct Panel
{
	SDL_GPUTexture *texture;
	int width, height;
	std::string shows;		// what it was drawn for: drawn again when that changes
};

// An empty picture in memory of this size, if panel needs drawing again to show this. Then Upload it.
SDL_Surface *Redraw( Panel *panel, int width, int height, const std::string &shows );
void Upload( SDL_GPUDevice *device, SDL_GPUCommandBuffer *cmd, Panel *panel, const SDL_Surface *from );

}

#endif
