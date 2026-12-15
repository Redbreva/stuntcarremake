/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

#include <string.h>
#include "dxstdafx.h"
#include "render/IRenderer.h"

extern IRenderer *CreateClassicRenderer( bool gpu );
extern IRenderer *CreateHiResRenderer( void );
#ifdef USE_GPU
extern IRenderer *CreateGpuRenderer( void );
#include "render/gpu/gpu_device.h"
#endif

IRenderer *CreateRenderer( const char *name )
{
	if (!strcmp( name, "classic" ))
#ifdef USE_GPU
		return CreateClassicRenderer( GpuAvailable() );	// with the GPU API if it can, so that F12 works
#else
		return CreateClassicRenderer( false );
#endif
	if (!strcmp( name, "classic-gl" ))
		return CreateClassicRenderer( false );	// always with OpenGL
	if (!strcmp( name, "stub" ))
		return CreateHiResRenderer();			// the OpenGL stand-in (render/hires_renderer.cpp)
	if (!strcmp( name, "hires" ))
#ifdef USE_GPU
		return CreateGpuRenderer();				// SDL 3's GPU API (render/gpu/)
#else
		return CreateHiResRenderer();			// no GPU renderer in this build: the stand-in
#endif
	return NULL;
}
