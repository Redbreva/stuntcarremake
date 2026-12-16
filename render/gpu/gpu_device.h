/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// The one GPU device that the renderers on SDL's GPU API share. It holds the game's window, so that
// F12 can change between them without closing anything.

#ifndef _GPU_DEVICE_H_
#define _GPU_DEVICE_H_

#include "render/gpu/gpu_shaders.h"		// SDL 3

// Whether this computer has a GPU driver that SDL can use (asked before the window is opened)
bool GpuAvailable( void );

// The device, made the first time, with the game's window (PlatformGPUWindow). Exits with a message
// if it can't be made. Each renderer gives it back when it's finished with; the last one closes it.
SDL_GPUDevice *GetGpuDevice( void );
void GiveBackGpuDevice( void );

// Vsync as the game asks for it now (PlatformSetSwapInterval): call before each picture
void ApplyGpuSwapInterval( void );

// The texture to draw the next picture on, and its size: the window's own, or with the BBC-style frame
// (render/gpu/bbc_frame.h) one of the frame's. NULL when the window is hidden or minimised. Then, when
// the picture is drawn and before cmd is submitted, FinishGpuPicture, which lays
// the menu's panels over it (render/gpu/panels.h). area: the part that isn't black bars, if not all.
SDL_GPUTexture *StartGpuPicture( SDL_GPUCommandBuffer *cmd, Uint32 *width, Uint32 *height );
void FinishGpuPicture( SDL_GPUCommandBuffer *cmd, const SDL_Rect *area = NULL );

#endif
