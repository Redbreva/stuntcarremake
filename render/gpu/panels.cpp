/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// See panels.h. They're drawn in memory (render/gpu/canvas.h), and only again when they change; the GPU
// then lays them over each picture.

#include "render/gpu/panels.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "StuntCarRacer.h"		// GameModeType, for gamepad.h
#include "platform/gamepad.h"
#include "platform/window.h"
#include "render/gpu/canvas.h"
#include "render/gpu/gpu_shaders.h"

using namespace Canvas;

namespace {

// Places and sizes are in units of their own: this many fit in the picture, or in the middle of it when it
// has another shape
#define PANELS_WIDTH		(1024.0f)
#define PANELS_HEIGHT		(1024.0f * 480.0f / 800.0f)

float unit = 1;							// pixels to one of them
Panel panels = { NULL, 0, 0, "" };
SDL_GPUGraphicsPipeline *blendPipeline = NULL;
SDL_GPUSampler *blendSampler = NULL;
SDL_GPUBuffer *square = NULL;

#define ARROW_LEFT		"\xE2\x86\x90"
#define ARROW_UP		"\xE2\x86\x91"
#define ARROW_RIGHT		"\xE2\x86\x92"
#define ARROW_DOWN		"\xE2\x86\x93"

void DrawPanel( SDL_Surface *to, float x, float y, float w, float h )
{
	float s = unit;
	Fill( to, x * s, y * s, w * s, h * s, 10 * s, 0x6E6252, 0.9f );
	Fill( to, (x + 1.5f) * s, (y + 1.5f) * s, (w - 3) * s, (h - 3) * s, 8.5f * s, 0x0C0E14 );
	// the picture shows through
	for (int py = static_cast<int>(y * s); py < SDL_min( to->h, static_cast<int>((y + h) * s) + 1 ); py++)
	{
		Uint8 *row = static_cast<Uint8 *>(to->pixels) + py * to->pitch;
		for (int px = static_cast<int>(x * s); px < SDL_min( to->w, static_cast<int>((x + w) * s) + 1 ); px++)
			row[px * 4 + 3] = static_cast<Uint8>( row[px * 4 + 3] * 0.84f );
	}
}

// One or two keys and what they do, in a column that begins at x, with the words at words
void DrawHint( SDL_Surface *to, const char *key, const char *key2, const char *text, float x, float words, float y )
{
	float s = unit;
	x = DrawKey( to, unit, key, x, y );
	if (key2[0])
		DrawKey( to, unit, key2, x, y );
	Text( to, text, words * s, (y + 6.5f) * s, 19 * s, 0, 0xFFFFFF );
}

const char *LeagueName( const PanelMenu &menu )
{
	return menu.superLeague ? "SUPER LEAGUE" : "STANDARD LEAGUE";
}

void DrawTracks( SDL_Surface *to, const PanelMenu &menu )
{
	float s = unit, x = 28, w = 356, h = 452, y = PANELS_HEIGHT - 24 - h;
	DrawPanel( to, x, y, w, h );
	Text( to, "CHOOSE A TRACK", (x + 22) * s, (y + 43) * s, 27 * s, 0, 0xFFD83C );
	Fill( to, (x + 22) * s, (y + 59) * s, (w - 44) * s, 2 * s, 0, 0xBA2416 );
	for (int i = 0; i < 8; i++)
	{
		float middle = y + 92 + i * 47;
		char number[2] = { static_cast<char>('1' + i), 0 };
		if (i == menu.track)
			Fill( to, (x + 12) * s, (middle - 21) * s, (w - 24) * s, 42 * s, 6 * s, 0x2C84C8 );
		DrawKey( to, unit, number, x + 22, middle );
		Text( to, menu.tracks[i], (x + 72) * s, (middle + 8) * s, 23 * s, 0, 0xFFFFFF );
	}

	// What's chosen, and what next
	if (menu.track < 0)
		return;
	w = 400;
	x = PANELS_WIDTH - 28 - w;
	h = 192.0f + (menu.joystick ? 40 : 0) + (menu.plainKeys ? 40 : 0);
	y = PANELS_HEIGHT - 24 - h;
	DrawPanel( to, x, y, w, h );
	Text( to, menu.tracks[menu.track], (x + 22) * s, (y + 43) * s, 27 * s, 0, 0xFFD83C );
	Text( to, LeagueName( menu ), (x + 22) * s, (y + 70) * s, 17 * s, 0, 0x50D0F0 );
	Fill( to, (x + 22) * s, (y + 84) * s, (w - 44) * s, 2 * s, 0, 0xBA2416 );
	float row = y + 115, words = x + (menu.joystick ? 130 : menu.plainKeys ? 88 : 72);
	if (menu.joystick)
	{
		DrawHint( to, "*D-PAD", "", "Choose a track", x + 22, words, row );
		row += 40;
	}
	DrawHint( to, "S", menu.joystick ? PadName( PAD_BOOST ) : "", "Select this track", x + 22, words, row );
	DrawHint( to, "L", "", "Change league", x + 22, words, row + 40 );
	if (menu.plainKeys)
		DrawHint( to, "ESC", "", "Quit", x + 22, words, row + 80 );
}

void DrawPreview( SDL_Surface *to, const PanelMenu &menu )
{
	float s = unit, x = 28, w = PANELS_WIDTH - 56, h = menu.plainKeys ? 267 : 228, y = PANELS_HEIGHT - 20 - h;
	DrawPanel( to, x, y, w, h );
	Text( to, menu.track < 0 ? "" : menu.tracks[menu.track], (x + 22) * s, (y + 41) * s, 27 * s, 0, 0xFFD83C );
	Text( to, LeagueName( menu ), (x + 324) * s, (y + 40) * s, 17 * s, 0, 0x50D0F0 );
	float start = DrawKey( to, unit, "S", x + 628, y + 33 );
	if (menu.joystick)
		start = DrawKey( to, unit, PadName( PAD_BOOST ), start, y + 33 );
	Text( to, "START THE RACE", (start + 6) * s, (y + 40) * s, 20 * s, 0, 0xFFD83C );
	Fill( to, (x + 22) * s, (y + 60) * s, (w - 44) * s, 2 * s, 0, 0xBA2416 );

	float left = x + 22, centre = x + 324, right = x + 628, row = y + 117;
	Text( to, "DRIVING", left * s, (y + 87) * s, 16 * s, 0, 0x50D0F0 );
	Text( to, "GAME", right * s, (y + 87) * s, 16 * s, 0, 0x50D0F0 );
	if (menu.joystick)
	{
		DrawHint( to, "*LEFT STICK", "", "Steer", left, left + 142, row );
		DrawHint( to, PadName( PAD_ACCELERATE ), "", "Accelerate", left, left + 142, row + 39 );
		DrawHint( to, PadName( PAD_BRAKE2 ), "", "Brake", left, left + 142, row + 78 );
		DrawHint( to, PadName( PAD_BOOST ), "", "Boost", centre, centre + 90, row );
		DrawHint( to, PadName( PAD_TURN ), "", "Turn round", centre, centre + 90, row + 39 );
		DrawHint( to, PadName( PAD_PAUSE ), "", "Pause and resume", right, right + 112, row );
		DrawHint( to, PadName( PAD_TRACKS ), "", "Track menu", right, right + 112, row + 39 );
	}
	else
	{
		DrawHint( to, ARROW_LEFT, ARROW_RIGHT, "Steer", left, left + 92, row );
		DrawHint( to, ARROW_UP, "", "Accelerate", left, left + 92, row + 39 );
		DrawHint( to, ARROW_DOWN, "", "Brake", left, left + 92, row + 78 );
		DrawHint( to, "SPACE", "", "Boost", centre, centre + 90, row );
		DrawHint( to, "R", "", "Turn round", centre, centre + 90, row + 39 );
		DrawHint( to, "P", "O", "Pause and resume", right, right + 112, row );
		DrawHint( to, "M", "", "Track menu", right, right + 112, row + 39 );
	}
	if (menu.canSwitch)
		DrawHint( to, "F12", "", "Classic or hi-res", right, right + 112, row + 78 );
	if (menu.plainKeys)
	{
		if (menu.scenery)
			DrawHint( to, "F4", "", "Scenery", left, left + (menu.joystick ? 142 : 92), row + 117 );
		DrawHint( to, "F9", "F10", "Faster, slower", centre, centre + 114, row + 117 );
		DrawHint( to, "ESC", "", "Quit", right, right + 112, row + 117 );
	}
}

void DrawGameOver( SDL_Surface *to, const PanelMenu &menu )
{
	float s = unit, w = 400, h = 152, x = (PANELS_WIDTH - w) / 2, y = 190;
	DrawPanel( to, x, y, w, h );
	Text( to, "GAME OVER", (x + 22) * s, (y + 43) * s, 27 * s, 0, 0xFFD83C );
	Text( to, menu.result, (x + 22) * s, (y + 70) * s, 17 * s, 0, 0x50D0F0 );
	Fill( to, (x + 22) * s, (y + 84) * s, (w - 44) * s, 2 * s, 0, 0xBA2416 );
	DrawHint( to, "M", menu.joystick ? PadName( PAD_BOOST ) : "", "Back to the tracks", x + 22, x + (menu.joystick ? 130 : 72), y + 115 );
}

// The car hangs over the track, and the player says when
void DrawOnCrane( SDL_Surface *to, const PanelMenu &menu )
{
	float s = unit, w = menu.joystick ? 314 : 268, h = 62, x = (PANELS_WIDTH - w) / 2, y = 116;
	DrawPanel( to, x, y, w, h );
	float words = DrawKey( to, unit, "SPACE", x + 20, y + 31 );
	if (menu.joystick)
		words = DrawKey( to, unit, PadName( PAD_BOOST ), words, y + 31 );
	Text( to, "DROP THE CAR", (words + 8) * s, (y + 38) * s, 20 * s, 0, 0xFFD83C );
}

// What DrawPanels needs: the text's shaders, and a square from 0 to 1 both as places and in the texture
void PreparePanels( SDL_GPUDevice *device, SDL_GPUCommandBuffer *cmd )
{
	if (blendPipeline)
		return;
	SDL_GPUShader *vs = CreateGpuShader( device, "text_vert", SDL_GPU_SHADERSTAGE_VERTEX, 0, 1 );
	SDL_GPUShader *fs = CreateGpuShader( device, "text_frag", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1 );
	SDL_GPUVertexBufferDescription buffer;
	SDL_zero( buffer );
	buffer.pitch = 4 * sizeof(float);
	buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
	SDL_GPUVertexAttribute attributes[2];
	SDL_zero( attributes );
	attributes[0].format = attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
	attributes[1].location = 1;
	attributes[1].offset = 2 * sizeof(float);
	SDL_GPUColorTargetDescription target;
	SDL_zero( target );
	target.format = SDL_GetGPUSwapchainTextureFormat( device, PlatformGPUWindow() );
	target.blend_state.enable_blend = true;
	target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
	target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
	target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
	target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
	target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
	target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
	SDL_GPUGraphicsPipelineCreateInfo info;
	SDL_zero( info );
	info.vertex_shader = vs;
	info.fragment_shader = fs;
	info.vertex_input_state.vertex_buffer_descriptions = &buffer;
	info.vertex_input_state.num_vertex_buffers = 1;
	info.vertex_input_state.vertex_attributes = attributes;
	info.vertex_input_state.num_vertex_attributes = 2;
	info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP;
	info.target_info.color_target_descriptions = &target;
	info.target_info.num_color_targets = 1;
	if (vs && fs)
		blendPipeline = SDL_CreateGPUGraphicsPipeline( device, &info );
	if (vs) SDL_ReleaseGPUShader( device, vs );
	if (fs) SDL_ReleaseGPUShader( device, fs );

	SDL_GPUSamplerCreateInfo samplerInfo;
	SDL_zero( samplerInfo );		// nearest: the sizes are the same
	samplerInfo.address_mode_u = samplerInfo.address_mode_v = samplerInfo.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
	blendSampler = SDL_CreateGPUSampler( device, &samplerInfo );

	static const float corners[16] = { 0, 0, 0, 0,  1, 0, 1, 0,  0, 1, 0, 1,  1, 1, 1, 1 };
	SDL_GPUBufferCreateInfo bufferInfo;
	SDL_zero( bufferInfo );
	bufferInfo.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
	bufferInfo.size = sizeof(corners);
	square = SDL_CreateGPUBuffer( device, &bufferInfo );
	SDL_GPUTransferBufferCreateInfo transferInfo;
	SDL_zero( transferInfo );
	transferInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
	transferInfo.size = sizeof(corners);
	SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer( device, &transferInfo );
	void *to = transfer ? SDL_MapGPUTransferBuffer( device, transfer, false ) : NULL;
	if (!blendPipeline || !blendSampler || !square || !to)
	{
		printf( "The menu can't be drawn: %s\n", SDL_GetError() );
		exit( 1 );
	}
	memcpy( to, corners, sizeof(corners) );
	SDL_UnmapGPUTransferBuffer( device, transfer );
	SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
	SDL_GPUTransferBufferLocation from = { transfer, 0 };
	SDL_GPUBufferRegion region = { square, 0, sizeof(corners) };
	SDL_UploadToGPUBuffer( copy, &from, &region, false );
	SDL_EndGPUCopyPass( copy );
	SDL_ReleaseGPUTransferBuffer( device, transfer );
}

}

void DrawPanels( SDL_GPUDevice *device, SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *picture, const SDL_Rect &area )
{
	PanelMenu menu;
	GetPanelMenu( &menu );
	if (menu.page == PanelMenu::NONE || area.w < 1 || area.h < 1)
		return;

	unit = SDL_min( area.w / PANELS_WIDTH, area.h / PANELS_HEIGHT );
	int w = SDL_clamp( static_cast<int>( lroundf( PANELS_WIDTH * unit ) ), 1, area.w );
	int h = SDL_clamp( static_cast<int>( lroundf( PANELS_HEIGHT * unit ) ), 1, area.h );
	if (panels.width != w || panels.height != h)
		CloseFonts();		// the last size's
	char now[80];
	SDL_snprintf( now, sizeof(now), "%d %d %d %d %d %d %d %d %s", menu.page, menu.track, menu.superLeague, menu.joystick,
				  menu.canSwitch, menu.scenery, menu.plainKeys, GamepadButtons(), menu.result );
	SDL_Surface *surface = Redraw( &panels, w, h, now );
	if (surface)
	{
		if (menu.page == PanelMenu::TRACKS)
			DrawTracks( surface, menu );
		else if (menu.page == PanelMenu::PREVIEW)
			DrawPreview( surface, menu );
		else if (menu.page == PanelMenu::ON_CRANE)
			DrawOnCrane( surface, menu );
		else
			DrawGameOver( surface, menu );
		Upload( device, cmd, &panels, surface );
		SDL_DestroySurface( surface );
	}
	PreparePanels( device, cmd );

	// The square goes in the middle of the area, on whole pixels
	static const float toClip[16] = { 2, 0, 0, 0,  0, -2, 0, 0,  0, 0, 1, 0,  -1, 1, 0, 1 };
	SDL_GPUViewport middle = { static_cast<float>(area.x + (area.w - w) / 2), static_cast<float>(area.y + (area.h - h) / 2),
							   static_cast<float>(w), static_cast<float>(h), 0.0f, 1.0f };
	static const float white[4] = { 1, 1, 1, 1 };
	SDL_GPUColorTargetInfo target;
	SDL_zero( target );
	target.texture = picture;
	target.load_op = SDL_GPU_LOADOP_LOAD;
	target.store_op = SDL_GPU_STOREOP_STORE;
	SDL_PushGPUVertexUniformData( cmd, 0, toClip, sizeof(toClip) );
	SDL_PushGPUFragmentUniformData( cmd, 0, white, sizeof(white) );
	SDL_GPURenderPass *pass = SDL_BeginGPURenderPass( cmd, &target, 1, NULL );
	SDL_BindGPUGraphicsPipeline( pass, blendPipeline );
	SDL_SetGPUViewport( pass, &middle );
	SDL_GPUBufferBinding vertices = { square, 0 };
	SDL_BindGPUVertexBuffers( pass, 0, &vertices, 1 );
	SDL_GPUTextureSamplerBinding texture = { panels.texture, blendSampler };
	SDL_BindGPUFragmentSamplers( pass, 0, &texture, 1 );
	SDL_DrawGPUPrimitives( pass, 4, 1, 0, 0 );
	SDL_EndGPURenderPass( pass );
}

void DestroyPanels( SDL_GPUDevice *device )
{
	if (panels.texture) SDL_ReleaseGPUTexture( device, panels.texture );
	if (blendPipeline) SDL_ReleaseGPUGraphicsPipeline( device, blendPipeline );
	if (blendSampler) SDL_ReleaseGPUSampler( device, blendSampler );
	if (square) SDL_ReleaseGPUBuffer( device, square );
	panels.texture = NULL;
	blendPipeline = NULL;
	blendSampler = NULL;
	square = NULL;
	CloseFonts();
}
