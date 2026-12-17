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
#define VALUE_LEFT		"\xE2\x97\x80"		// triangles
#define VALUE_RIGHT		"\xE2\x96\xB6"

#ifdef __APPLE__
#define KEY_ENTER		"RETURN"
#else
#define KEY_ENTER		"ENTER"
#endif

#define ROW_HEIGHT		(44.0f)
#define VALUE_WIDTH		(116.0f)		// room for "Standard" between the triangles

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

// The rows of the menu, with the bar on one of them. Returns where the next thing can go.
float DrawRows( SDL_Surface *to, const PanelMenu &menu, float x, float y, float w )
{
	float s = unit;
	bool keys = false;
	for (int i = 0; i < menu.rowCount; i++)
		keys = keys || menu.rows[i].key[0];
	for (int i = 0; i < menu.rowCount; i++)
	{
		const PanelMenu::Row &row = menu.rows[i];
		float middle = y + ROW_HEIGHT * (i + 0.5f), right = x + w - 44;
		if (i == menu.bar)
			Fill( to, (x + 12) * s, (middle - 20) * s, (w - 24) * s, 40 * s, 6 * s, 0x2C84C8 );
		if (row.key[0])
			DrawKey( to, unit, row.key, x + 22, middle );
		Text( to, row.text, (x + (keys ? 72 : 26)) * s, (middle + 8) * s, 22 * s, 0, 0xFFFFFF );
		if (!row.value[0])
			continue;
		Text( to, row.value, (right - VALUE_WIDTH / 2) * s, (middle + 8) * s, 22 * s, 0.5f, (i == menu.bar) ? 0xFFFFFF : 0x50D0F0 );
		if (i == menu.bar)
		{
			Text( to, VALUE_LEFT, (right - VALUE_WIDTH - 4) * s, (middle + 6) * s, 16 * s, 0.5f, 0xFFFFFF );
			Text( to, VALUE_RIGHT, (right + 4) * s, (middle + 6) * s, 16 * s, 0.5f, 0xFFFFFF );
		}
	}
	return y + ROW_HEIGHT * menu.rowCount;
}

// A heading with a line under it, and perhaps a smaller one. Returns where the next thing can go.
float DrawHeading( SDL_Surface *to, const char *heading, const char *smaller, float x, float y, float w )
{
	float s = unit, line = smaller ? 84 : 59;
	Text( to, heading, (x + 22) * s, (y + 43) * s, 27 * s, 0, 0xFFD83C );
	if (smaller)
		Text( to, smaller, (x + 22) * s, (y + 70) * s, 17 * s, 0, 0x50D0F0 );
	Fill( to, (x + 22) * s, (y + line) * s, (w - 44) * s, 2 * s, 0, 0xBA2416 );
	return y + line + 9;
}

// A panel with a heading and the rows, and that is all
float RowsPanelHeight( const PanelMenu &menu, bool smaller )
{
	return (smaller ? 93 : 68) + ROW_HEIGHT * menu.rowCount + 10;
}

void DrawRowsPanel( SDL_Surface *to, const PanelMenu &menu, const char *heading, const char *smaller, float x, float y, float w )
{
	DrawPanel( to, x, y, w, RowsPanelHeight( menu, smaller != NULL ) );
	DrawRows( to, menu, x, DrawHeading( to, heading, smaller, x, y, w ), w );
}

// The main menu, the track menu and the settings: the rows on the left, and on the right how to use them
void DrawTrackMenu( SDL_Surface *to, const PanelMenu &menu )
{
	const bool tracks = (menu.page == PanelMenu::TRACKS), settings = (menu.page == PanelMenu::SETTINGS);
	float w = settings ? 500 : 356;
	DrawRowsPanel( to, menu, tracks ? "CHOOSE A TRACK" : settings ? "SETTINGS" : "STUNT CAR RACER", NULL,
				   28, PANELS_HEIGHT - 24 - RowsPanelHeight( menu, false ), w );

	const bool change = tracks || settings, back = tracks || settings;
	const int hints = 2 + (change ? 1 : 0) + (back ? 1 : 0);
	w = menu.joystick ? 380 : 320;
	float h = 40.0f * hints + 20 + (tracks ? 85 : 0), x = PANELS_WIDTH - 28 - w, y = PANELS_HEIGHT - 24 - h;
	DrawPanel( to, x, y, w, h );
	float row = y + 30, words = x + (menu.joystick ? 196 : 122);
	if (tracks)
		row = DrawHeading( to, menu.track, LeagueName( menu ), x, y, w ) + 22;
	if (menu.joystick)
		DrawHint( to, "*D-PAD", "", change ? "Move, change" : "Move", x + 22, words, row );
	else
	{
		DrawHint( to, ARROW_UP, ARROW_DOWN, "Move", x + 22, words, row );
		if (change)
			DrawHint( to, ARROW_LEFT, ARROW_RIGHT, settings ? "Change" : "Change league", x + 22, words, row += 40 );
	}
	if (menu.joystick && change)
		DrawHint( to, "*LEFT STICK", "", "The same", x + 22, words, row += 40 );
	DrawHint( to, KEY_ENTER, menu.joystick ? PadName( PAD_BOOST ) : "", "Choose", x + 22, words, row += 40 );
	if (back)
		DrawHint( to, "ESC", menu.joystick ? PadName( PAD_BRAKE ) : "", "Back", x + 22, words, row += 40 );
}

void DrawPreview( SDL_Surface *to, const PanelMenu &menu )
{
	float s = unit, x = 28, w = PANELS_WIDTH - 56, h = menu.plainKeys ? 267 : 228, y = PANELS_HEIGHT - 20 - h;

	// What to do next, over the controls
	float rowsHeight = ROW_HEIGHT * menu.rowCount + 20;
	DrawPanel( to, x, y - 12 - rowsHeight, 250, rowsHeight );
	DrawRows( to, menu, x, y - 12 - rowsHeight + 10, 250 );

	DrawPanel( to, x, y, w, h );
	Text( to, menu.track, (x + 22) * s, (y + 41) * s, 27 * s, 0, 0xFFD83C );
	Text( to, LeagueName( menu ), (x + 324) * s, (y + 40) * s, 17 * s, 0, 0x50D0F0 );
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
		DrawHint( to, PadName( PAD_PAUSE ), "", "Pause", right, right + 112, row );
		DrawHint( to, PadName( PAD_TRACKS ), "", "Track menu", right, right + 112, row + 39 );
	}
	else
	{
		DrawHint( to, ARROW_LEFT, ARROW_RIGHT, "Steer", left, left + 92, row );
		DrawHint( to, ARROW_UP, "", "Accelerate", left, left + 92, row + 39 );
		DrawHint( to, ARROW_DOWN, "", "Brake", left, left + 92, row + 78 );
		DrawHint( to, "SPACE", "", "Boost", centre, centre + 90, row );
		DrawHint( to, "R", "", "Turn round", centre, centre + 90, row + 39 );
		DrawHint( to, "ESC", "P", "Pause", right, right + 112, row );
		DrawHint( to, "M", "", "Track menu", right, right + 112, row + 39 );
	}
	if (menu.canSwitch)
		DrawHint( to, "F12", "", "Classic or hi-res", right, right + 112, row + 78 );
	if (menu.plainKeys)
	{
		if (menu.scenery)
			DrawHint( to, "F4", "", "Scenery", left, left + (menu.joystick ? 142 : 92), row + 117 );
		DrawHint( to, "F9", "F10", "Faster, slower", centre, centre + 114, row + 117 );
	}
}

// In the middle of the race's picture
void DrawInRace( SDL_Surface *to, const PanelMenu &menu )
{
	const bool paused = (menu.page == PanelMenu::PAUSED);
	DrawRowsPanel( to, menu, paused ? "PAUSED" : "GAME OVER", paused ? NULL : menu.result, (PANELS_WIDTH - 360) / 2, 140, 360 );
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
	char state[80];
	SDL_snprintf( state, sizeof(state), "%d %d %d %d %d %d %d %d %s", menu.page, menu.bar, menu.superLeague, menu.joystick,
				  menu.canSwitch, menu.scenery, menu.plainKeys, GamepadButtons(), menu.result );
	std::string now = std::string( state ) + "|" + menu.track;
	for (int i = 0; i < menu.rowCount; i++)
		now = now + "|" + menu.rows[i].text + "=" + menu.rows[i].value;
	SDL_Surface *surface = Redraw( &panels, w, h, now );
	if (surface)
	{
		if (menu.page == PanelMenu::PREVIEW)
			DrawPreview( surface, menu );
		else if (menu.page == PanelMenu::ON_CRANE)
			DrawOnCrane( surface, menu );
		else if (menu.page == PanelMenu::PAUSED || menu.page == PanelMenu::GAME_ENDED)
			DrawInRace( surface, menu );
		else
			DrawTrackMenu( surface, menu );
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
