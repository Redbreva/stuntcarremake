/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// The original drawing code (OnFrameRender, dx_linux.cpp and friends), behind IRenderer. It wraps
// that code rather than moving it, so the game files stay close to upstream. Unlike a new renderer,
// it still reads the game's variables directly, and the track menu still rebuilds its track and car.

#include "dxstdafx.h"
#include <string.h>
#include "render/IRenderer.h"

// In StuntCarRacer.cpp
extern void CreateFonts();
extern void CloseFonts();
extern void LoadTextures();
extern void OnWindowResized( int width, int height );
extern IDirect3DDevice9 pd3dDevice;	// the game's device (not DXUTGetD3DDevice(), which is another one)
extern void CALLBACK OnFrameRender( IDirect3DDevice9 *pd3dDevice, double fTime, float fElapsedTime, void *pUserContext );

namespace {

struct ClassicRenderer : public IRenderer
{
	bool Create( void )
	{
		CreateFonts();
		LoadTextures();
		return true;
	}

	void Destroy( void )
	{
		CloseFonts();
	}

	void Resize( int width, int height )
	{
		OnWindowResized( width, height );
	}

	// Smooth drawing (render/smooth.cpp) keeps its own copy of the fraction
	void DrawFrame( const GameState &, double )
	{
		glClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT );
		OnFrameRender( &pd3dDevice, DXUTGetTime(), 0.0f, NULL );
	}
};

}

IRenderer *CreateRenderer( const char *name )
{
	if (!strcmp( name, "classic" ))
		return new ClassicRenderer();
	return NULL;
}
