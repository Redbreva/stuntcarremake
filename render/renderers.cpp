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

IRenderer *CreateRenderer( const char *name )
{
	if (!strcmp( name, "classic" ))
		return CreateClassicRenderer();
	if (!strcmp( name, "hires" ))
		return CreateHiResRenderer();
	return NULL;
}
