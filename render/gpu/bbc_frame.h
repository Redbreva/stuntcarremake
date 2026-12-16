/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// The BBC-style frame: the game's picture above a strip of twelve red function keys, in one fixed
// shape, with black round it when the window has another. It looks and works like the frame of the
// BBC games in the same collection (their BBCFrame.swift, which this follows).
//
// The renderers know nothing about it: StartGpuPicture (render/gpu/gpu_device.h) gives them a texture
// of the picture's size to draw on, in place of the window, and FinishGpuPicture puts that in the
// window with the strip. What the keys say and do is the game's business (StuntCarRacer.cpp).
//
// Only with SDL's GPU API. Other builds, --renderer=classic-gl and --no-frame have the plain window.

#ifndef _BBC_FRAME_H_
#define _BBC_FRAME_H_

#ifdef USE_GPU

#include "dx_linux.h"		// SDL 3, the way the game needs it

// The frame's size in its own units, as in the BBC games: theirs is 1024 by 768 and 64 for the strip.
// This game's picture is wider, 800 by 480.
#define FRAME_WIDTH			(1024.0f)
#define FRAME_PICTURE		(1024.0f * 480.0f / 800.0f)
#define FRAME_STRIP			(64.0f)
#define FRAME_HEIGHT		(FRAME_PICTURE + FRAME_STRIP)

bool FrameOn( void );
void FrameTurnOn( void );		// before the window is opened

// The size of the picture in a window of this size, in pixels
void FramePictureSize( int *width, int *height );

// An event for the frame: a function key (not with Shift), Escape, or the mouse on the strip. True if
// it was one, and the game should not have it.
bool FrameEvent( const SDL_Event &event );

// For gpu_device.cpp: the texture to draw the picture on, and then the picture and the strip in the window
SDL_GPUTexture *FrameStart( SDL_GPUDevice *device, SDL_Window *window, Uint32 *width, Uint32 *height );
void FrameFinish( SDL_GPUDevice *device, SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *screen );
void FrameDestroy( SDL_GPUDevice *device );

// The game's side (StuntCarRacer.cpp)

enum FrameKeyState { FRAME_KEY_NORMAL, FRAME_KEY_ON, FRAME_KEY_DIM };	// red, blue (it's on), can't be used now

struct FrameKey
{
	const char *title;			// "" for none
	const char *status;			// what it's set to, or ""
	FrameKeyState state;
};

void GetFrameKeys( FrameKey keys[12] );
void FrameKeyPressed( int key );	// 1 to 12
bool FrameControlsShown( void );	// the controls page, in place of the picture

// The track menu, the track preview and the end of the game: panels over the picture, in place of the game's own text
struct FrameMenu
{
	enum Page { NONE, TRACKS, PREVIEW, GAME_ENDED } page;
	char tracks[8][32];			// the names
	int track;					// the one chosen, 0 to 7, or -1
	bool superLeague;
	bool joystick;				// F8: show the gamepad's buttons
	bool canSwitch;				// F12 changes between classic and hi-res
	const char *result;			// how the race ended, for GAME_ENDED
};

void GetFrameMenu( FrameMenu *menu );

#else

#define FrameOn() (false)

#endif
#endif
