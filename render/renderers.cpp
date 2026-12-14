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

extern IRenderer *CreateClassicRenderer( void );
extern IRenderer *CreateHiResRenderer( void );
#ifdef USE_GPU
extern IRenderer *CreateGpuRenderer( void );
#endif

IRenderer *CreateRenderer( const char *name )
{
	if (!strcmp( name, "classic" ))
		return CreateClassicRenderer();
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
