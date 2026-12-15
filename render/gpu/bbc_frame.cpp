/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// See bbc_frame.h. The strip and the controls page are drawn into ordinary memory, and only again
// when they change; the GPU then just copies them to the window with each picture.

#include "render/gpu/bbc_frame.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <map>
#include <string>
#include "platform/window.h"

namespace {

struct Rect
{
	int x, y, w, h;
};

// Where things are in the window, in pixels from its top left
struct Layout
{
	Rect picture, strip;
	float scale;			// pixels to a unit of the frame
};

// A picture made in memory, and the GPU's copy of it
struct Panel
{
	SDL_GPUTexture *texture;
	int width, height;
	std::string shows;		// what it was drawn for: drawn again when that changes
};

bool frameOn = false;
Layout layout;
SDL_GPUTexture *picture = NULL;			// what the renderer draws on
int pictureWidth = 0, pictureHeight = 0;
Panel strip = { NULL, 0, 0, "" }, page = { NULL, 0, 0, "" };
std::map<int, TTF_Font *> fonts;		// by size in pixels
int hover = -1;							// the key under the mouse, 0 to 11, or -1

Layout Fit( int width, int height )
{
	Layout l;
	l.scale = SDL_min( width / FRAME_WIDTH, height / FRAME_HEIGHT );
	l.picture.w = static_cast<int>( lroundf( FRAME_WIDTH * l.scale ) );
	l.picture.h = static_cast<int>( lroundf( FRAME_PICTURE * l.scale ) );
	l.strip.h = static_cast<int>( lroundf( FRAME_STRIP * l.scale ) );

	// The window keeps the frame's shape to the nearest point, so there can be a few pixels over:
	// the strip has them, rather than a thin black line at an edge
	int spareWidth = width - l.picture.w, spareHeight = height - l.picture.h - l.strip.h;
	l.strip.w = l.picture.w;
	if (abs( spareWidth ) <= 4)
		l.picture.w = l.strip.w = width;
	if (abs( spareHeight ) <= 4)
		l.strip.h += spareHeight;

	l.picture.x = l.strip.x = (width - l.picture.w) / 2;
	l.picture.y = (height - l.picture.h - l.strip.h) / 2;
	l.strip.y = l.picture.y + l.picture.h;
	return l;
}

// Key i's button, in the strip's own pixels
SDL_FRect Button( int i )
{
	float s = layout.scale, margin = 8 * s, gap = 4 * s;
	float w = (layout.strip.w - 2 * margin - 11 * gap) / 12;
	SDL_FRect r = { margin + i * (w + gap), 6 * s, w, layout.strip.h - 12 * s };
	return r;
}

// The key at a place in the window (in points, as the mouse gives it), or -1
int KeyAt( float x, float y )
{
	SDL_Window *window = PlatformGPUWindow();
	int points = 0, pointsHigh, pixels = 0, pixelsHigh;
	if (!window || !SDL_GetWindowSize( window, &points, &pointsHigh ) || !SDL_GetWindowSizeInPixels( window, &pixels, &pixelsHigh ) || points < 1)
		return -1;
	float k = static_cast<float>(pixels) / points;
	SDL_FPoint p = { x * k - layout.strip.x, y * k - layout.strip.y };
	for (int i = 0; i < 12; i++)
	{
		SDL_FRect r = Button( i );
		if (SDL_PointInRectFloat( &p, &r ))
			return i;
	}
	return -1;
}

int FunctionKey( SDL_Keycode key )		// 1 to 12, or 0
{
	return (key >= SDLK_F1 && key <= SDLK_F12) ? static_cast<int>(key - SDLK_F1) + 1 : 0;
}

// Drawing in memory. Colours are 0xRRGGBB.

TTF_Font *Font( float size )
{
	int pixels = SDL_max( 6, static_cast<int>( lroundf( size ) ) );
	std::map<int, TTF_Font *>::iterator found = fonts.find( pixels );
	if (found != fonts.end())
		return found->second;

	TTF_Font *font = NULL;
#ifdef __APPLE__
	// Menlo Bold, as the BBC games have: the second face in the file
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

// A rectangle with round corners (radius 0: square) and smooth edges
void Fill( SDL_Surface *to, float x, float y, float w, float h, float radius, unsigned rgb )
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
			float cover = SDL_clamp( 0.5f - outside, 0.0f, 1.0f );
			for (int k = 0; k < 3; k++)
			{
				float colour = static_cast<float>( (rgb >> (16 - 8 * k)) & 255 );
				row[px * 4 + k] = static_cast<Uint8>( row[px * 4 + k] * (1 - cover) + colour * cover + 0.5f );
			}
		}
	}
}

// Text with its baseline at y. align: 0 from x, 0.5 centred on x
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

void DrawStrip( SDL_Surface *to, const FrameKey keys[12] )
{
	float s = layout.scale;
	Fill( to, 0, 0, static_cast<float>(to->w), static_cast<float>(to->h), 0, 0x1C1A18 );
	Fill( to, 0, 0, static_cast<float>(to->w), 2 * s, 0, 0x6E6252 );
	for (int i = 0; i < 12; i++)
	{
		const FrameKey &key = keys[i];
		bool dim = key.state == FRAME_KEY_DIM, hovered = hover == i && !dim;
		unsigned face, top, bottom;
		switch (key.state)
		{
		case FRAME_KEY_ON:	face = hovered ? 0x409EE4 : 0x2C84C8; top = 0x6EC3FF; bottom = 0x144473; break;
		case FRAME_KEY_DIM:	face = 0x462824; top = 0x5C3832; bottom = 0x280E0A; break;
		default:			face = hovered ? 0xDA3422 : 0xBA2416; top = hovered ? 0xF86C56 : 0xE14C38; bottom = 0x70100A; break;
		}
		SDL_FRect r = Button( i );
		Fill( to, r.x - s, r.y - s, r.w + 2 * s, r.h + 2 * s, 5 * s, 0x0C0A0A );
		Fill( to, r.x, r.y, r.w, r.h, 4 * s, face );
		Fill( to, r.x + 2 * s, r.y + s, r.w - 4 * s, 2 * s, 0, top );
		Fill( to, r.x + 2 * s, r.y + r.h - 3 * s, r.w - 4 * s, 2 * s, 0, bottom );

		char name[8];
		SDL_snprintf( name, sizeof(name), "F%d", i + 1 );
		float middle = r.x + r.w / 2;
		Text( to, name, middle, r.y + 14 * s, 11 * s, 0.5f, dim ? 0x8C7870 : 0xFFF0B9 );
		Text( to, key.title, middle, r.y + 28 * s, 10 * s, 0.5f, dim ? 0x8C7870 : 0xFFFFFF );
		Text( to, key.status, middle, r.y + 42 * s, 10 * s, 0.5f, dim ? 0x8C7870 : 0xFFE46E );
	}
}

// The controls page, at the picture's size
void DrawPage( SDL_Surface *to, const char *control )
{
	static const char *lines[][3] =
	{
		{ "DRIVING",				"KEYS",						"JOYSTICK (GAMEPAD)" },
		{ "Steer",					"Left and right arrows",	"Left stick or D-pad" },
		{ "Accelerate",				"Up arrow",					"Right trigger" },
		{ "Brake",					"Down arrow",				"Left trigger or B (Circle)" },
		{ "Boost",					"Space or Shift",			"A (Cross)" },
		{ "Turn the car round",		"R",						"" },
		{ "", "", "" },
		{ "GAME",					"",							"" },
		{ "Choose a track",			"1 to 8",					"D-pad" },
		{ "Select, then start",		"F1 or S",					"A (Cross)" },
		{ "Pause and resume",		"F2, or P and O",			"Start (Options)" },
		{ "Back to the tracks",		"F11 or M",					"Back (Share or Create)" },
		{ "Smooth classic picture",	"I",						"" },
#ifdef __APPLE__
		{ "Full screen",			"F10 or Cmd+Return",		"" },
		{ "Quit",					"Cmd+Q, or close the window", "" },
#else
		{ "Full screen",			"F10",						"" },
		{ "Quit",					"Close the window",			"" },
#endif
	};
	float s = layout.scale, middle = to->w / 2.0f, y = 118 * s;
	Fill( to, 0, 0, static_cast<float>(to->w), static_cast<float>(to->h), 0, 0x000000 );
	Text( to, "CONTROLS", middle, 62 * s, 34 * s, 0.5f, 0xFFD83C );
	Fill( to, 96 * s, 80 * s, to->w - 192 * s, 2 * s, 0, 0xBA2416 );
	for (size_t i = 0; i < sizeof(lines) / sizeof(lines[0]); i++)
	{
		bool heading = i == 0 || !lines[i - 1][0][0];
		Text( to, lines[i][0], 96 * s, y, 16 * s, 0, heading ? 0x50D0F0 : 0xFFFFFF );
		Text( to, lines[i][1], 380 * s, y, 16 * s, 0, heading ? 0x50D0F0 : 0xFFE46E );
		Text( to, lines[i][2], 670 * s, y, 16 * s, 0, heading ? 0x50D0F0 : 0xFFE46E );
		y += (lines[i][0][0] ? 28 : 14) * s;
	}
	std::string now = std::string( "F8 CHOOSES KEYS OR JOYSTICK.  NOW: " ) + control;
	Text( to, now.c_str(), middle, 560 * s, 15 * s, 0.5f, 0xFFF0B9 );
	Text( to, "PRESS F6 TO GO BACK", middle, 588 * s, 15 * s, 0.5f, 0x50D0F0 );
}

// The GPU's copy of a picture in memory, in a texture of the panel's own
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
		printf( "The function keys can't be drawn: %s\n", SDL_GetError() );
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

// An empty picture in memory, the size of r, if panel needs drawing again to show this
SDL_Surface *Redraw( Panel *panel, const Rect &r, const std::string &shows )
{
	if (panel->texture && panel->width == r.w && panel->height == r.h && panel->shows == shows)
		return NULL;
	SDL_Surface *surface = SDL_CreateSurface( r.w, r.h, SDL_PIXELFORMAT_RGBA32 );
	if (surface)
	{
		memset( surface->pixels, 255, static_cast<size_t>(surface->pitch) * surface->h );
		panel->shows = shows;
	}
	return surface;
}

void Copy( SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *from, int width, int height, SDL_GPUTexture *screen, const Rect &r, bool first )
{
	SDL_GPUBlitInfo blit;
	SDL_zero( blit );
	blit.source.texture = from;
	blit.source.w = width;
	blit.source.h = height;
	blit.destination.texture = screen;
	blit.destination.x = r.x;
	blit.destination.y = r.y;
	blit.destination.w = r.w;
	blit.destination.h = r.h;
	blit.load_op = first ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;		// black round the frame
	blit.clear_color.a = 1.0f;
	blit.filter = SDL_GPU_FILTER_NEAREST;		// the sizes are the same
	SDL_BlitGPUTexture( cmd, &blit );
}

}

bool FrameOn( void )
{
	return frameOn;
}

void FrameTurnOn( void )
{
	frameOn = true;
}

void FramePictureSize( int *width, int *height )
{
	if (!frameOn)
		return;
	layout = Fit( *width, *height );
	*width = layout.picture.w;
	*height = layout.picture.h;
}

bool FrameEvent( const SDL_Event &event )
{
	if (!frameOn)
		return false;
	switch (event.type)
	{
	case SDL_EVENT_KEY_DOWN:
	case SDL_EVENT_KEY_UP:
	{
		if (event.key.key == SDLK_ESCAPE)
			return true;				// quit with the window's button or Cmd+Q
		int key = FunctionKey( event.key.key );
		if (!key || (event.key.mod & (SDL_KMOD_SHIFT | SDL_KMOD_GUI)))
			return false;				// with Shift, the function keys do what they did before the strip
		if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat)
		{
			FrameKey keys[12];
			GetFrameKeys( keys );
			if (keys[key - 1].state != FRAME_KEY_DIM)
				FrameKeyPressed( key );
		}
		return true;
	}
	case SDL_EVENT_MOUSE_MOTION:
		hover = KeyAt( event.motion.x, event.motion.y );
		return true;
	case SDL_EVENT_WINDOW_MOUSE_LEAVE:
		hover = -1;
		return true;
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
		if (event.button.button == SDL_BUTTON_LEFT)
		{
			int key = KeyAt( event.button.x, event.button.y );
			if (key >= 0)
			{
				// As if it was pressed on the keyboard, so that a recording has it too
				SDL_Event press;
				SDL_zero( press );
				press.type = SDL_EVENT_KEY_DOWN;
				press.key.down = true;
				press.key.key = SDLK_F1 + key;
				SDL_PushEvent( &press );
			}
		}
		return true;
	}
	return false;
}

SDL_GPUTexture *FrameStart( SDL_GPUDevice *device, SDL_Window *window, Uint32 *width, Uint32 *height )
{
	layout = Fit( static_cast<int>(*width), static_cast<int>(*height) );
	if (!picture || pictureWidth != layout.picture.w || pictureHeight != layout.picture.h)
	{
		if (picture)
			SDL_ReleaseGPUTexture( device, picture );
		pictureWidth = SDL_max( 1, layout.picture.w );
		pictureHeight = SDL_max( 1, layout.picture.h );
		SDL_GPUTextureCreateInfo info;
		SDL_zero( info );
		info.type = SDL_GPU_TEXTURETYPE_2D;
		info.format = SDL_GetGPUSwapchainTextureFormat( device, window );	// the renderers' pipelines are for the window
		info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
		info.width = pictureWidth;
		info.height = pictureHeight;
		info.layer_count_or_depth = 1;
		info.num_levels = 1;
		info.sample_count = SDL_GPU_SAMPLECOUNT_1;
		picture = SDL_CreateGPUTexture( device, &info );
		if (!picture)
		{
			printf( "The frame can't make its picture: %s\n", SDL_GetError() );
			exit( 1 );
		}
		CloseFonts();		// the last size's
	}
	*width = pictureWidth;
	*height = pictureHeight;
	return picture;
}

void FrameFinish( SDL_GPUDevice *device, SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *screen )
{
	FrameKey keys[12];
	GetFrameKeys( keys );
	std::string shows;
	for (int i = 0; i < 12; i++)
		shows += std::string( keys[i].title ) + "/" + keys[i].status + "/" + static_cast<char>('0' + keys[i].state) + ";";
	SDL_Surface *surface = Redraw( &strip, layout.strip, shows + static_cast<char>('A' + hover + 1) );
	if (surface)
	{
		DrawStrip( surface, keys );
		Upload( device, cmd, &strip, surface );
		SDL_DestroySurface( surface );
	}

	bool controls = FrameControlsShown();
	if (controls && (surface = Redraw( &page, layout.picture, keys[7].status )))
	{
		DrawPage( surface, keys[7].status );
		Upload( device, cmd, &page, surface );
		SDL_DestroySurface( surface );
	}

	Copy( cmd, controls ? page.texture : picture, pictureWidth, pictureHeight, screen, layout.picture, true );
	Copy( cmd, strip.texture, strip.width, strip.height, screen, layout.strip, false );
}

void FrameDestroy( SDL_GPUDevice *device )
{
	if (picture) SDL_ReleaseGPUTexture( device, picture );
	if (strip.texture) SDL_ReleaseGPUTexture( device, strip.texture );
	if (page.texture) SDL_ReleaseGPUTexture( device, page.texture );
	picture = strip.texture = page.texture = NULL;
	CloseFonts();
}
