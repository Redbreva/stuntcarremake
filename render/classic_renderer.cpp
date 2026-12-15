/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// The original drawing code (OnFrameRender, dx_linux.cpp and friends), behind IRenderer. It wraps
// that code rather than moving it, so the game files stay close to upstream. Unlike a new renderer,
// it still reads the game's variables directly.
//
// It draws with OpenGL, or with SDL's GPU API (render/gpu/classic_gpu.h), which F12 needs.

#include "dxstdafx.h"
#include <string.h>
#include "render/IRenderer.h"
#include "render/gpu/classic_gpu.h"
#include "platform/frame_stats.h"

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
	bool gpu;

	ClassicRenderer( bool withGpu ) : gpu( withGpu ) {}

	bool UsesOpenGL( void ) { return !gpu; }

	bool Create( void )
	{
#ifdef USE_GPU
		if (gpu)
			ClassicGpuCreate();
#endif
		CreateFonts();
		LoadTextures();
		return true;
	}

	void Destroy( void )
	{
		CloseFonts();
#ifdef USE_GPU
		if (gpu)
			ClassicGpuDestroy();
#endif
	}

	void Resize( int width, int height )
	{
		OnWindowResized( width, height );
	}

	// Smooth drawing (render/smooth.cpp) keeps its own copy of the fraction
	void DrawFrame( const GameState &, double )
	{
#ifdef USE_GPU
		if (gpu)
		{
			ClassicGpuStart();
			OnFrameRender( &pd3dDevice, DXUTGetTime(), 0.0f, NULL );
			FrameStatsDraw();
			ClassicGpuShow();
			return;
		}
#endif
		glClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT );
		OnFrameRender( &pd3dDevice, DXUTGetTime(), 0.0f, NULL );
	}
};

}

IRenderer *CreateClassicRenderer( bool gpu )
{
	return new ClassicRenderer( gpu );
}
