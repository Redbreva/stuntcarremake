/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

#include <stdio.h>
#include <stdlib.h>
#include "render/gpu/gpu_device.h"
#include "render/gpu/panels.h"
#include "platform/window.h"

static SDL_GPUDevice *device = NULL;
static int users = 0;
static int swapInterval = -1;		// the one the window has
static SDL_GPUTexture *screen = NULL;	// the window's texture, for the picture being drawn
static Uint32 screenWidth, screenHeight;

bool GpuAvailable( void )
{
	return SDL_GPUSupportsShaderFormats( GpuShaderFormats(), NULL );
}

SDL_GPUDevice *GetGpuDevice( void )
{
	if (users++ > 0)
		return device;

	SDL_Window *window = PlatformGPUWindow();
	device = SDL_CreateGPUDevice( GpuShaderFormats(), false, NULL );
	if (!window || !device || !SDL_ClaimWindowForGPUDevice( device, window ))
	{
		printf( "The renderer can't use the GPU: %s\n", SDL_GetError() );
		exit( 1 );
	}
	// One picture at a time: starting the next one waits until the last is on the screen, as an
	// OpenGL swap does. The main loop's pacing expects that (StuntCarRacer.cpp, SmoothPass: a
	// picture that returns early is followed by a sleep, which can miss a refresh), and it keeps
	// the delay between the controls and the screen short.
	SDL_SetGPUAllowedFramesInFlight( device, 1 );
	swapInterval = -1;
	return device;
}

void GiveBackGpuDevice( void )
{
	if (users == 0 || --users > 0)
		return;
	DestroyPanels( device );
	SDL_ReleaseWindowFromGPUDevice( device, PlatformGPUWindow() );
	SDL_DestroyGPUDevice( device );
	device = NULL;
}

void ApplyGpuSwapInterval( void )
{
	int wanted = PlatformGetSwapInterval() ? 1 : 0;
	if (wanted == swapInterval)
		return;
	SDL_Window *window = PlatformGPUWindow();
	SDL_GPUPresentMode mode = SDL_GPU_PRESENTMODE_VSYNC;
	if (!wanted && SDL_WindowSupportsGPUPresentMode( device, window, SDL_GPU_PRESENTMODE_IMMEDIATE ))
		mode = SDL_GPU_PRESENTMODE_IMMEDIATE;
	else if (!wanted && SDL_WindowSupportsGPUPresentMode( device, window, SDL_GPU_PRESENTMODE_MAILBOX ))
		mode = SDL_GPU_PRESENTMODE_MAILBOX;
	SDL_SetGPUSwapchainParameters( device, window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, mode );
	swapInterval = wanted;
}

SDL_GPUTexture *StartGpuPicture( SDL_GPUCommandBuffer *cmd, Uint32 *width, Uint32 *height )
{
	screen = NULL;
	if (!SDL_WaitAndAcquireGPUSwapchainTexture( cmd, PlatformGPUWindow(), &screen, &screenWidth, &screenHeight ) || !screen)
		return NULL;
	*width = screenWidth;
	*height = screenHeight;
	return screen;
}

void FinishGpuPicture( SDL_GPUCommandBuffer *cmd, const SDL_Rect *area )
{
	SDL_Rect all = { 0, 0, static_cast<int>(screenWidth), static_cast<int>(screenHeight) };
	DrawPanels( device, cmd, screen, area ? *area : all );
}
