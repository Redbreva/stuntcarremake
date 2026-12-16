/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// See bbc_frame.h. The strip, the controls page and the menu's panels are drawn into ordinary memory,
// and only again when they change; the GPU then just puts them in the window with each picture.

#include "render/gpu/bbc_frame.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <map>
#include <string>
#include "StuntCarRacer.h"		// GameModeType, for gamepad.h
#include "platform/gamepad.h"
#include "platform/window.h"
#include "render/gpu/gpu_shaders.h"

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
Panel strip = { NULL, 0, 0, "" }, page = { NULL, 0, 0, "" }, panels = { NULL, 0, 0, "" };
SDL_GPUGraphicsPipeline *blendPipeline = NULL;	// for panels, which the picture shows through
SDL_GPUSampler *blendSampler = NULL;
SDL_GPUBuffer *square = NULL;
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

// Part of a pixel, or all of it (cover 1), in this colour
void Blend( Uint8 *pixel, unsigned rgb, float cover )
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

// A rectangle with round corners (radius 0: square) and smooth edges. alpha: how solid, 0 to 1
void Fill( SDL_Surface *to, float x, float y, float w, float h, float radius, unsigned rgb, float alpha = 1.0f )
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

// A line with round ends, or if it has no length, a ring of this radius
void Line( SDL_Surface *to, float x1, float y1, float x2, float y2, float width, unsigned rgb, float radius = 0 )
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

// Text with its baseline at y. align: 0 from x, 0.5 centred on x, 1 up to x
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

// The gamepad's buttons have the names that are on the one in use. * marks a button, for DrawKey.
enum PadButton { PAD_BOOST, PAD_BRAKE, PAD_TURN, PAD_ACCELERATE, PAD_BRAKE2, PAD_PAUSE, PAD_TRACKS };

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
void DrawSymbol( SDL_Surface *to, const char *name, float x, float y, float r )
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

// A key with its name on it, 30 high; y is its middle. A name that begins with * is a button or stick
// of the gamepad, which is dark with round ends. Returns where the next thing can go. In the frame's
// units; size makes it smaller.
float DrawKey( SDL_Surface *to, const char *name, float x, float y, float size = 1 )
{
	float s = layout.scale * size;		// pixels to one of the key's own units
	float px = x * layout.scale, py = y * layout.scale;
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

// The controls page, at the picture's size
void DrawPage( SDL_Surface *to, const char *control )
{
	// The last two are the gamepad's
	const char *lines[][4] =
	{
		{ "DRIVING",				"KEYS",						"JOYSTICK (GAMEPAD)",		"" },
		{ "Steer",					"Left and right arrows",	"*LEFT STICK",				"*D-PAD" },
		{ "Accelerate",				"Up arrow",					PadName( PAD_ACCELERATE ),	"" },
		{ "Brake",					"Down arrow",				PadName( PAD_BRAKE2 ),		PadName( PAD_BRAKE ) },
		{ "Boost",					"Space or Shift",			PadName( PAD_BOOST ),		"" },
		{ "Turn the car round",		"R",						PadName( PAD_TURN ),		"" },
		{ "", "", "", "" },
		{ "GAME",					"",							"",							"" },
		{ "Choose a track",			"1 to 8",					"*D-PAD",					"" },
		{ "Select, then start",		"F1 or S",					PadName( PAD_BOOST ),		"" },
		{ "Pause and resume",		"F2, or P and O",			PadName( PAD_PAUSE ),		"" },
		{ "Back to the tracks",		"F11 or M",					PadName( PAD_TRACKS ),		"" },
		{ "Smooth classic picture",	"I",						"",							"" },
#ifdef __APPLE__
		{ "Full screen",			"F10 or Cmd+Return",		"",							"" },
		{ "Quit",					"Cmd+Q, or close the window", "",						"" },
#else
		{ "Full screen",			"F10",						"",							"" },
		{ "Quit",					"Close the window",			"",							"" },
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
		if (heading)
			Text( to, lines[i][2], 670 * s, y, 16 * s, 0, 0x50D0F0 );
		else if (lines[i][2][0])
		{
			float next = DrawKey( to, lines[i][2], 670, y / s - 5.5f, 0.8f );
			if (lines[i][3][0])
				DrawKey( to, lines[i][3], next, y / s - 5.5f, 0.8f );
		}
		y += (lines[i][0][0] ? 28 : 14) * s;
	}
	std::string now = std::string( "F8 CHOOSES KEYS OR JOYSTICK.  NOW: " ) + control;
	Text( to, now.c_str(), middle, 560 * s, 15 * s, 0.5f, 0xFFF0B9 );
	Text( to, "PRESS F6 TO GO BACK", middle, 588 * s, 15 * s, 0.5f, 0x50D0F0 );
}

// The menu's panels. Places and sizes are in the frame's units. They name the game's own keys, which work
// without the strip too, and not the strip's: the panels are meant for the versions without it as well.

#define ARROW_LEFT		"\xE2\x86\x90"
#define ARROW_UP		"\xE2\x86\x91"
#define ARROW_RIGHT		"\xE2\x86\x92"
#define ARROW_DOWN		"\xE2\x86\x93"

void DrawPanel( SDL_Surface *to, float x, float y, float w, float h )
{
	float s = layout.scale;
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
	float s = layout.scale;
	x = DrawKey( to, key, x, y );
	if (key2[0])
		DrawKey( to, key2, x, y );
	Text( to, text, words * s, (y + 6.5f) * s, 19 * s, 0, 0xFFFFFF );
}

const char *LeagueName( const FrameMenu &menu )
{
	return menu.superLeague ? "SUPER LEAGUE" : "STANDARD LEAGUE";
}

void DrawTracks( SDL_Surface *to, const FrameMenu &menu )
{
	float s = layout.scale, x = 28, w = 356, h = 452, y = FRAME_PICTURE - 24 - h;
	DrawPanel( to, x, y, w, h );
	Text( to, "CHOOSE A TRACK", (x + 22) * s, (y + 43) * s, 27 * s, 0, 0xFFD83C );
	Fill( to, (x + 22) * s, (y + 59) * s, (w - 44) * s, 2 * s, 0, 0xBA2416 );
	for (int i = 0; i < 8; i++)
	{
		float middle = y + 92 + i * 47;
		char number[2] = { static_cast<char>('1' + i), 0 };
		if (i == menu.track)
			Fill( to, (x + 12) * s, (middle - 21) * s, (w - 24) * s, 42 * s, 6 * s, 0x2C84C8 );
		DrawKey( to, number, x + 22, middle );
		Text( to, menu.tracks[i], (x + 72) * s, (middle + 8) * s, 23 * s, 0, 0xFFFFFF );
	}

	// What's chosen, and what next
	if (menu.track < 0)
		return;
	w = 400;
	x = FRAME_WIDTH - 28 - w;
	h = menu.joystick ? 232 : 192;
	y = FRAME_PICTURE - 24 - h;
	DrawPanel( to, x, y, w, h );
	Text( to, menu.tracks[menu.track], (x + 22) * s, (y + 43) * s, 27 * s, 0, 0xFFD83C );
	Text( to, LeagueName( menu ), (x + 22) * s, (y + 70) * s, 17 * s, 0, 0x50D0F0 );
	Fill( to, (x + 22) * s, (y + 84) * s, (w - 44) * s, 2 * s, 0, 0xBA2416 );
	float row = y + 115, words = x + (menu.joystick ? 130 : 72);
	if (menu.joystick)
	{
		DrawHint( to, "*D-PAD", "", "Choose a track", x + 22, words, row );
		row += 40;
	}
	DrawHint( to, "S", menu.joystick ? PadName( PAD_BOOST ) : "", "Select this track", x + 22, words, row );
	DrawHint( to, "L", "", "Change league", x + 22, words, row + 40 );
}

void DrawPreview( SDL_Surface *to, const FrameMenu &menu )
{
	float s = layout.scale, x = 28, w = FRAME_WIDTH - 56, h = 228, y = FRAME_PICTURE - 20 - h;
	DrawPanel( to, x, y, w, h );
	Text( to, menu.track < 0 ? "" : menu.tracks[menu.track], (x + 22) * s, (y + 41) * s, 27 * s, 0, 0xFFD83C );
	Text( to, LeagueName( menu ), (x + 324) * s, (y + 40) * s, 17 * s, 0, 0x50D0F0 );
	float start = DrawKey( to, "S", x + 628, y + 33 );
	if (menu.joystick)
		start = DrawKey( to, PadName( PAD_BOOST ), start, y + 33 );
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
		DrawHint( to, PadName( PAD_BOOST ), "", "Boost", centre, centre + 82, row );
		DrawHint( to, PadName( PAD_TURN ), "", "Turn round", centre, centre + 82, row + 39 );
		DrawHint( to, PadName( PAD_PAUSE ), "", "Pause and resume", right, right + 106, row );
		DrawHint( to, PadName( PAD_TRACKS ), "", "Track menu", right, right + 106, row + 39 );
	}
	else
	{
		DrawHint( to, ARROW_LEFT, ARROW_RIGHT, "Steer", left, left + 92, row );
		DrawHint( to, ARROW_UP, "", "Accelerate", left, left + 92, row + 39 );
		DrawHint( to, ARROW_DOWN, "", "Brake", left, left + 92, row + 78 );
		DrawHint( to, "SPACE", "", "Boost", centre, centre + 82, row );
		DrawHint( to, "R", "", "Turn round", centre, centre + 82, row + 39 );
		DrawHint( to, "P", "O", "Pause and resume", right, right + 106, row );
		DrawHint( to, "M", "", "Track menu", right, right + 106, row + 39 );
	}
	if (menu.canSwitch)
		DrawHint( to, "F12", "", "Classic or hi-res", right, right + 106, row + 78 );
}

void DrawGameOver( SDL_Surface *to, const FrameMenu &menu )
{
	float s = layout.scale, w = 400, h = 152, x = (FRAME_WIDTH - w) / 2, y = 190;
	DrawPanel( to, x, y, w, h );
	Text( to, "GAME OVER", (x + 22) * s, (y + 43) * s, 27 * s, 0, 0xFFD83C );
	Text( to, menu.result, (x + 22) * s, (y + 70) * s, 17 * s, 0, 0x50D0F0 );
	Fill( to, (x + 22) * s, (y + 84) * s, (w - 44) * s, 2 * s, 0, 0xBA2416 );
	DrawHint( to, "M", menu.joystick ? PadName( PAD_BOOST ) : "", "Back to the tracks", x + 22, x + (menu.joystick ? 130 : 72), y + 115 );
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
		memset( surface->pixels, 0, static_cast<size_t>(surface->pitch) * surface->h );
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

// What PutPanels needs: the text's shaders, and a square from 0 to 1 both as places and in the texture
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

// Lay the panels over the picture
void PutPanels( SDL_GPUCommandBuffer *cmd )
{
	static const float toClip[16] = { 2, 0, 0, 0,  0, -2, 0, 0,  0, 0, 1, 0,  -1, 1, 0, 1 };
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
	SDL_GPUBufferBinding vertices = { square, 0 };
	SDL_BindGPUVertexBuffers( pass, 0, &vertices, 1 );
	SDL_GPUTextureSamplerBinding texture = { panels.texture, blendSampler };
	SDL_BindGPUFragmentSamplers( pass, 0, &texture, 1 );
	SDL_DrawGPUPrimitives( pass, 4, 1, 0, 0 );
	SDL_EndGPURenderPass( pass );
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
	if (controls && (surface = Redraw( &page, layout.picture, std::string( keys[7].status ) + static_cast<char>('0' + GamepadButtons()) )))
	{
		DrawPage( surface, keys[7].status );
		Upload( device, cmd, &page, surface );
		SDL_DestroySurface( surface );
	}

	FrameMenu menu;
	GetFrameMenu( &menu );
	if (!controls && menu.page != FrameMenu::NONE)
	{
		char now[80];
		SDL_snprintf( now, sizeof(now), "%d %d %d %d %d %s", menu.page, menu.track, menu.superLeague, menu.joystick, GamepadButtons(), menu.result );
		if ((surface = Redraw( &panels, layout.picture, now )))
		{
			if (menu.page == FrameMenu::TRACKS)
				DrawTracks( surface, menu );
			else if (menu.page == FrameMenu::PREVIEW)
				DrawPreview( surface, menu );
			else
				DrawGameOver( surface, menu );
			Upload( device, cmd, &panels, surface );
			SDL_DestroySurface( surface );
		}
		PreparePanels( device, cmd );
		PutPanels( cmd );
	}

	Copy( cmd, controls ? page.texture : picture, pictureWidth, pictureHeight, screen, layout.picture, true );
	Copy( cmd, strip.texture, strip.width, strip.height, screen, layout.strip, false );
}

void FrameDestroy( SDL_GPUDevice *device )
{
	if (picture) SDL_ReleaseGPUTexture( device, picture );
	if (strip.texture) SDL_ReleaseGPUTexture( device, strip.texture );
	if (page.texture) SDL_ReleaseGPUTexture( device, page.texture );
	if (panels.texture) SDL_ReleaseGPUTexture( device, panels.texture );
	picture = strip.texture = page.texture = panels.texture = NULL;
	if (blendPipeline) SDL_ReleaseGPUGraphicsPipeline( device, blendPipeline );
	if (blendSampler) SDL_ReleaseGPUSampler( device, blendSampler );
	if (square) SDL_ReleaseGPUBuffer( device, square );
	blendPipeline = NULL;
	blendSampler = NULL;
	square = NULL;
	CloseFonts();
}
