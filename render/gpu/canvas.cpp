/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// See canvas.h

#include "render/gpu/canvas.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>
#include "StuntCarRacer.h"		// GameModeType, for gamepad.h
#include "platform/gamepad.h"

namespace Canvas {

static std::map<int, TTF_Font *> fonts;		// by size in pixels

static TTF_Font *Font( float size )
{
	int pixels = SDL_max( 6, static_cast<int>( lroundf( size ) ) );
	std::map<int, TTF_Font *>::iterator found = fonts.find( pixels );
	if (found != fonts.end())
		return found->second;

	TTF_Font *font = NULL;
#ifdef __APPLE__
	// Menlo Bold: the second face in the file
	SDL_PropertiesID options = SDL_CreateProperties();
	SDL_SetStringProperty( options, TTF_PROP_FONT_CREATE_FILENAME_STRING, "/System/Library/Fonts/Menlo.ttc" );
	SDL_SetFloatProperty( options, TTF_PROP_FONT_CREATE_SIZE_FLOAT, static_cast<float>(pixels) );
	SDL_SetNumberProperty( options, TTF_PROP_FONT_CREATE_FACE_NUMBER, 1 );
	font = TTF_OpenFontWithProperties( options );
	SDL_DestroyProperties( options );
#endif
	if (!font)
		font = TTF_OpenFont( "DejaVuSans-Bold.ttf", static_cast<float>(pixels) );
	fonts[pixels] = font;
	return font;
}

void CloseFonts( void )
{
	for (std::map<int, TTF_Font *>::iterator i = fonts.begin(); i != fonts.end(); ++i)
		if (i->second)
			TTF_CloseFont( i->second );
	fonts.clear();
}

// Part of a pixel, or all of it (cover 1), in this colour
static void Blend( Uint8 *pixel, unsigned rgb, float cover )
{
	if (cover <= 0)
		return;
	float under = pixel[3] / 255.0f * (1 - cover), total = cover + under;
	for (int k = 0; k < 3; k++)
	{
		float colour = static_cast<float>( (rgb >> (16 - 8 * k)) & 255 );
		pixel[k] = static_cast<Uint8>( (pixel[k] * under + colour * cover) / total + 0.5f );
	}
	pixel[3] = static_cast<Uint8>( total * 255 + 0.5f );
}

void Fill( SDL_Surface *to, float x, float y, float w, float h, float radius, unsigned rgb, float alpha )
{
	int x1 = SDL_max( 0, static_cast<int>( floorf( x ) ) ), x2 = SDL_min( to->w, static_cast<int>( ceilf( x + w ) ) );
	int y1 = SDL_max( 0, static_cast<int>( floorf( y ) ) ), y2 = SDL_min( to->h, static_cast<int>( ceilf( y + h ) ) );
	for (int py = y1; py < y2; py++)
	{
		Uint8 *row = static_cast<Uint8 *>(to->pixels) + py * to->pitch;
		for (int px = x1; px < x2; px++)
		{
			// how far the middle of the pixel is outside the shape (inside: below 0)
			float dx = fabsf( px + 0.5f - (x + w / 2) ) - (w / 2 - radius);
			float dy = fabsf( py + 0.5f - (y + h / 2) ) - (h / 2 - radius);
			float outside = hypotf( SDL_max( dx, 0.0f ), SDL_max( dy, 0.0f ) ) + SDL_min( SDL_max( dx, dy ), 0.0f ) - radius;
			Blend( row + px * 4, rgb, SDL_clamp( 0.5f - outside, 0.0f, 1.0f ) * alpha );
		}
	}
}

void Line( SDL_Surface *to, float x1, float y1, float x2, float y2, float width, unsigned rgb, float radius )
{
	float reach = radius + width / 2 + 1, dx = x2 - x1, dy = y2 - y1, length2 = dx * dx + dy * dy;
	int left = SDL_max( 0, static_cast<int>( SDL_min( x1, x2 ) - reach ) ), right = SDL_min( to->w, static_cast<int>( SDL_max( x1, x2 ) + reach ) + 1 );
	int top = SDL_max( 0, static_cast<int>( SDL_min( y1, y2 ) - reach ) ), bottom = SDL_min( to->h, static_cast<int>( SDL_max( y1, y2 ) + reach ) + 1 );
	for (int py = top; py < bottom; py++)
		for (int px = left; px < right; px++)
		{
			float x = px + 0.5f - x1, y = py + 0.5f - y1;
			float along = length2 > 0 ? SDL_clamp( (x * dx + y * dy) / length2, 0.0f, 1.0f ) : 0;
			float away = fabsf( hypotf( x - along * dx, y - along * dy ) - radius ) - width / 2;
			Blend( static_cast<Uint8 *>(to->pixels) + py * to->pitch + px * 4, rgb, SDL_clamp( 0.5f - away, 0.0f, 1.0f ) );
		}
}

void Text( SDL_Surface *to, const char *text, float x, float baseline, float size, float align, unsigned rgb )
{
	TTF_Font *font = Font( size );
	if (!font || !text[0])
		return;
	SDL_Color colour = { static_cast<Uint8>(rgb >> 16), static_cast<Uint8>(rgb >> 8), static_cast<Uint8>(rgb), 255 };
	SDL_Surface *drawn = TTF_RenderText_Blended( font, text, 0, colour );
	if (!drawn)
		return;
	SDL_Rect place = { static_cast<int>( lroundf( x - drawn->w * align ) ), static_cast<int>( lroundf( baseline ) ) - TTF_GetFontAscent( font ), drawn->w, drawn->h };
	SDL_BlitSurface( drawn, NULL, to, &place );
	SDL_DestroySurface( drawn );
}

const char *PadName( PadButton button )
{
	static const char *names[4][7] =		// by GamepadMake
	{
		{ "*A", "*B", "*Y", "*R TRIGGER", "*L TRIGGER", "*START", "*BACK" },
		{ "*CROSS", "*CIRCLE", "*TRIANGLE", "*R2", "*L2", "*START", "*SELECT" },
		{ "*CROSS", "*CIRCLE", "*TRIANGLE", "*R2", "*L2", "*OPTIONS", "*SHARE" },
		{ "*CROSS", "*CIRCLE", "*TRIANGLE", "*R2", "*L2", "*OPTIONS", "*CREATE" },
	};
	return names[GamepadButtons()][button];
}

// A PlayStation symbol round x, y, in pixels, about r from its middle to its edge
static void DrawSymbol( SDL_Surface *to, const char *name, float x, float y, float r )
{
	float width = r * 0.34f;
	if (!strcmp( name, "CROSS" ))
	{
		float d = r * 0.8f;
		Line( to, x - d, y - d, x + d, y + d, width, 0x8FB4F5 );
		Line( to, x - d, y + d, x + d, y - d, width, 0x8FB4F5 );
	}
	else if (!strcmp( name, "CIRCLE" ))
		Line( to, x, y, x, y, width, 0xFF7B86, r * 0.92f );
	else
	{
		float side = r * 0.95f, top = y - r * 1.08f, bottom = y + r * 0.62f;
		Line( to, x, top, x + side, bottom, width, 0x4FE0B0 );
		Line( to, x + side, bottom, x - side, bottom, width, 0x4FE0B0 );
		Line( to, x - side, bottom, x, top, width, 0x4FE0B0 );
	}
}

float DrawKey( SDL_Surface *to, float unit, const char *name, float x, float y, float size )
{
	float s = unit * size;		// pixels to one of the key's own units
	float px = x * unit, py = y * unit;
	bool pad = name[0] == '*';
	if (pad)
		name++;
	bool symbol = pad && (!strcmp( name, "CROSS" ) || !strcmp( name, "CIRCLE" ) || !strcmp( name, "TRIANGLE" ));
	TTF_Font *font = Font( 16 * s );
	int w = 0, h = 0;
	if (font && !symbol)
		TTF_GetStringSize( font, name, 0, &w, &h );
	float width = SDL_max( pad ? 30.0f : 32.0f, symbol ? 0.0f : w / s + 18 ), middle = px + width / 2 * s;
	if (pad)
	{
		Fill( to, px, py - 15 * s, width * s, 30 * s, 15 * s, 0xC8C4B8 );
		Fill( to, px + 2 * s, py - 13 * s, (width - 4) * s, 26 * s, 13 * s, symbol ? 0x20242E : 0x3A4252 );
		if (symbol)
			DrawSymbol( to, name, middle, py, 7.5f * s );
		else
			Text( to, name, middle, py + 5.5f * s, 16 * s, 0.5f, 0xFFFFFF );
	}
	else
	{
		Fill( to, px, py - 15 * s, width * s, 30 * s, 5 * s, 0x8E8A80 );
		Fill( to, px, py - 15 * s, width * s, 27 * s, 5 * s, 0xF2EEE2 );
		Text( to, name, middle, py + 4.5f * s, 16 * s, 0.5f, 0x1C1A18 );
	}
	return x + (width + 6) * size;
}

void Upload( SDL_GPUDevice *device, SDL_GPUCommandBuffer *cmd, Panel *panel, const SDL_Surface *from )
{
	if (!panel->texture || panel->width != from->w || panel->height != from->h)
	{
		if (panel->texture)
			SDL_ReleaseGPUTexture( device, panel->texture );
		SDL_GPUTextureCreateInfo info;
		SDL_zero( info );
		info.type = SDL_GPU_TEXTURETYPE_2D;
		info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
		info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
		info.width = from->w;
		info.height = from->h;
		info.layer_count_or_depth = 1;
		info.num_levels = 1;
		info.sample_count = SDL_GPU_SAMPLECOUNT_1;
		panel->texture = SDL_CreateGPUTexture( device, &info );
		panel->width = from->w;
		panel->height = from->h;
	}
	SDL_GPUTransferBufferCreateInfo info;
	SDL_zero( info );
	info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
	info.size = static_cast<Uint32>(from->w) * from->h * 4;
	SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer( device, &info );
	Uint8 *to = transfer ? static_cast<Uint8 *>( SDL_MapGPUTransferBuffer( device, transfer, false ) ) : NULL;
	if (!panel->texture || !to)
	{
		printf( "The keys and panels can't be drawn: %s\n", SDL_GetError() );
		exit( 1 );
	}
	for (int y = 0; y < from->h; y++)
		memcpy( to + static_cast<size_t>(y) * from->w * 4, static_cast<const Uint8 *>(from->pixels) + static_cast<size_t>(y) * from->pitch, from->w * 4 );
	SDL_UnmapGPUTransferBuffer( device, transfer );

	SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
	SDL_GPUTextureTransferInfo source;
	SDL_zero( source );
	source.transfer_buffer = transfer;
	SDL_GPUTextureRegion region;
	SDL_zero( region );
	region.texture = panel->texture;
	region.w = from->w;
	region.h = from->h;
	region.d = 1;
	SDL_UploadToGPUTexture( copy, &source, &region, true );
	SDL_EndGPUCopyPass( copy );
	SDL_ReleaseGPUTransferBuffer( device, transfer );
}

SDL_Surface *Redraw( Panel *panel, int width, int height, const std::string &shows )
{
	if (panel->texture && panel->width == width && panel->height == height && panel->shows == shows)
		return NULL;
	SDL_Surface *surface = SDL_CreateSurface( width, height, SDL_PIXELFORMAT_RGBA32 );
	if (surface)
	{
		memset( surface->pixels, 0, static_cast<size_t>(surface->pitch) * surface->h );
		panel->shows = shows;
	}
	return surface;
}

}
