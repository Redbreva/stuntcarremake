/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// What draws the game. A renderer only reads the game, through core/GameState.h: the game logic
// of each tick is finished separately (FinishGameTick in StuntCarRacer.cpp), so a renderer can be
// swapped, or left out, without changing the game.
//
// A renderer that needs to rebuild something when the track or the car changes (a new track,
// Super League on or off) watches GameState for it (race.track, race.super_league).

#ifndef _IRENDERER
#define _IRENDERER

#include "core/GameState.h"

struct IRenderer
{
	virtual bool Create( void ) = 0;				// after the window and the OpenGL context exist
	virtual void Destroy( void ) = 0;
	virtual void Resize( int width, int height ) = 0;	// drawable size, in pixels
	// One picture: every view in state.views[] it can draw (MaxViews), each in its part of the
	// window, then anything over the whole window (dividers, a shared map). fraction: how far to
	// draw between the previous game step (0) and the latest (1); below 1 only with smooth drawing
	virtual void DrawFrame( const GameState &state, double fraction ) = 0;
	// How many views it can draw at once (split screen): the game asks before offering more than
	// one. Both renderers draw one for now
	virtual int MaxViews( void ) { return 1; }
	// true: always draw one picture per screen refresh, between the game steps in
	// RecentGameSteps(). false: only with --smooth or the I key (the classic renderer)
	virtual bool WantsSmoothPasses( void ) { return false; }
	// false: the renderer draws in the window with SDL's GPU API and shows its own pictures
	// (PlatformGPUWindow); the game's OpenGL context goes on a hidden window
	virtual bool UsesOpenGL( void ) { return true; }
	// F8: load the models again (the hi-res renderer's Models/*.glb, after an export from Blender)
	virtual void ReloadModels( void ) {}
	// --model-viewer: the car on a turntable instead of the game (the hi-res renderer)
	virtual void ShowModelViewer( void ) {}
	virtual ~IRenderer() {}
};

// The renderer called name ("classic", "classic-gl", "hires" or "stub": render/renderers.cpp), or NULL if
// there isn't one
IRenderer *CreateRenderer( const char *name );

#endif	/* _IRENDERER */
