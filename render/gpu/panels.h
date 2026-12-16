/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// The track menu, the track preview and GAME OVER: panels with the choices and the keys, which the picture
// shows through. Over the classic and the hi-res picture alike, when they're drawn with SDL's GPU API; with
// OpenGL the game has plain text instead (StuntCarRacer.cpp: RenderText).
//
// They name the game's own keys, or the gamepad's buttons as they're marked on the one in use.

#ifndef _PANELS_H_
#define _PANELS_H_

#ifdef USE_GPU

#include "dx_linux.h"		// SDL 3, the way the game needs it

struct PanelMenu
{
	enum Page { NONE, TRACKS, PREVIEW, ON_CRANE, GAME_ENDED } page;
	char tracks[8][32];			// the names
	int track;					// the one chosen, 0 to 7, or -1
	bool superLeague;
	bool joystick;				// show the gamepad's buttons
	bool canSwitch;				// F12 changes between classic and hi-res
	bool scenery;				// F4 changes the scenery
	bool plainKeys;				// show Escape, F4, F9 and F10 too
	const char *result;			// how the race ended, for GAME_ENDED
};

// The game's side (StuntCarRacer.cpp): what to show now
void GetPanelMenu( PanelMenu *menu );

// Draw them on this part of a finished picture (FinishGpuPicture does), and free what they use
void DrawPanels( SDL_GPUDevice *device, SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *picture, const SDL_Rect &area );
void DestroyPanels( SDL_GPUDevice *device );

#endif
#endif
