/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

#include <math.h>
#include <glm/gtc/matrix_transform.hpp>
#include "render/gpu/car_model.h"

namespace {

const float PI = 3.14159265358979f;
typedef glm::vec3 V;

// The tub's cross-sections, front to back: z, half width, bottom, top
struct Section { float z, halfWidth, bottom, top; };
const Section TUB[] = {
	{ -152.0f, 20.0f, -24.0f, -2.0f },
	{ -128.0f, 27.0f, -27.0f, 6.0f },
	{ -85.0f, 31.0f, -29.0f, 14.0f },
	{ -35.0f, 33.0f, -30.0f, 18.0f },
	{ 20.0f, 33.0f, -30.0f, 23.0f },
	{ 58.0f, 30.0f, -30.0f, 18.0f },
	{ 100.0f, 25.0f, -29.0f, 10.0f },
	{ 145.0f, 19.0f, -27.8f, -2.5f },
	{ 162.0f, 17.0f, -27.0f, -8.6f },
	{ 174.0f, 17.5f, -26.0f, -12.0f },
};

// The body leans nose down about the front axle, which lifts its tail (HIGH_RAKE in build_car.py)
const float HIGH_RAKE = 2.4f * PI / 180.0f;

// A cross-section ring starting at the right-hand beltline, over the top to the left one (the
// first DECK + 1 points), then down and round underneath back to the start
const int CORNER = 5;
const int RING = 4 * (CORNER + 1);
std::vector<V> TubRing( const Section &s )
{
	float halfY = (s.top - s.bottom) / 2, centreY = (s.top + s.bottom) / 2;
	float radius = fminf( fminf( s.halfWidth, halfY ) * 0.9f, 11.0f );
	std::vector<V> r = RoundedRect( s.halfWidth, halfY, radius, s.z, CORNER, centreY );
	return r;
}

}

void BuildWheel( ModelBuilder &b, float radius, float width, bool front )
{
	const float hw = width / 2, rim = radius * 0.64f;
	const Material TYRE = MakeMaterial( 0x1d1d1f, 0.0f, 0.85f, PATTERN_TYRE );
	const Material POLISHED = MakeMaterial( 0xd9dadc, 1.0f, 0.12f, PATTERN_CHROME );
	const Material DARK_METAL = MakeMaterial( 0x3a3b3e, 1.0f, 0.45f, PATTERN_CAST );
	const Material DISC = MakeMaterial( 0x8a8784, 1.0f, 0.38f, PATTERN_BRUSHED );
	const Material NUT = MakeMaterial( 0xc8c8ca, 1.0f, 0.2f, PATTERN_CHROME );
	const V axis( 1, 0, 0 );

	// The tyre: sidewalls bulging out, a flat tread with rounded shoulders. In proportion to the
	// tyre (h is the sidewall's height), so the cockpit's small tyres have the same shape as the
	// big ones: the radius only grows from the bead to the tread
	const float h = radius - rim;
	std::vector<V> outline = {
		V( rim + 0.04f * h, -0.92f * hw, 0 ), V( rim + 0.18f * h, -hw, 0 ), V( rim + 0.5f * h, -1.03f * hw, 0 ), V( rim + 0.8f * h, -0.99f * hw, 0 ),
		V( radius - 0.05f * h, -0.9f * hw, 0 ), V( radius - 0.01f * h, -0.78f * hw, 0 ), V( radius, -0.62f * hw, 0 ),
		V( radius, 0.62f * hw, 0 ), V( radius - 0.01f * h, 0.78f * hw, 0 ), V( radius - 0.05f * h, 0.9f * hw, 0 ),
		V( rim + 0.8f * h, 0.99f * hw, 0 ), V( rim + 0.5f * h, 1.03f * hw, 0 ), V( rim + 0.18f * h, hw, 0 ), V( rim + 0.04f * h, 0.92f * hw, 0 ) };
	std::vector<V> smooth = SmoothPath( outline, 5 );
	std::vector<glm::vec2> profile;
	for (size_t i = 0; i < smooth.size(); i++)
		profile.push_back( glm::vec2( smooth[i].x, smooth[i].y ) );
	b.Lathe( profile, V( 0 ), axis, 72, TYRE );

	// The rim's barrel inside the tyre, and its polished lip on the outside
	b.Lathe( { glm::vec2( rim + 0.6f, -hw + 1.0f ), glm::vec2( rim, -hw + 1.6f ), glm::vec2( rim, hw - 1.6f ), glm::vec2( rim + 0.6f, hw - 1.0f ) },
			 V( 0 ), axis, 48, DARK_METAL );
	std::vector<V> lip;
	for (int s = 0; s <= 48; s++)
	{
		float a = s * 2 * PI / 48;
		lip.push_back( V( hw - 1.2f, rim * cosf( a ), rim * sinf( a ) ) );
	}
	b.Tube( lip, 1.1f, 10, POLISHED );

	// The face: a dished centre and five slotted spokes (a "slot mag"), lug nuts, a domed cap
	float face = hw - 2.5f;
	b.Lathe( { glm::vec2( 0.0f, face + 3.2f ), glm::vec2( rim * 0.12f, face + 3.0f ), glm::vec2( rim * 0.2f, face + 2.2f ),
			   glm::vec2( rim * 0.26f, face + 1.0f ), glm::vec2( rim * 0.3f, face - 0.5f ) }, V( 0 ), axis, 32, POLISHED );
	for (int s = 0; s < 5; s++)
	{
		float a = s * 2 * PI / 5;
		glm::mat4 saved = b.transform;
		b.transform = glm::rotate( saved, a, axis );
		b.RoundedBox( V( face - 0.6f, rim * 0.62f, 0 ), V( 1.1f, rim * 0.36f, rim * 0.13f ), 0.8f, POLISHED, 2 );
		b.RoundedBox( V( face - 0.2f, rim * 0.18f, rim * 0.16f ), V( 0.6f, 0.9f, 0.9f ), 0.5f, NUT, 1 );		// a lug nut
		b.transform = saved;
	}
	// the slots between the spokes show the dark brake disc behind
	b.Lathe( { glm::vec2( rim * 0.3f, face - 1.5f ), glm::vec2( rim * 0.96f, face - 1.5f ) }, V( 0 ), axis, 40,
			 MakeMaterial( 0x2c2d30, 1.0f, 0.5f, PATTERN_CAST ) );

	// The brake disc, drilled-looking, behind the face
	b.Lathe( { glm::vec2( rim * 0.35f, -1.5f ), glm::vec2( rim * 0.82f, -1.5f ), glm::vec2( rim * 0.82f, 1.5f ), glm::vec2( rim * 0.35f, 1.5f ) },
			 V( 0 ), axis, 48, DISC );
	(void)front;
}

void BuildCarModel( CarModel &car, bool superLeague )
{
	const unsigned PAINT = superLeague ? 0x2b3fae : 0xb01e26;
	const unsigned PAINT_DARK = superLeague ? 0x1c2670 : 0x6e1317;
	const Material BODY = MakeMaterial( PAINT, 0.45f, 0.35f, PATTERN_PAINT );
	const Material DECK = MakeMaterial( 0xeeeeea, 0.15f, 0.35f, PATTERN_PAINT );
	const Material CAGE = MakeMaterial( PAINT_DARK, 0.5f, 0.32f, PATTERN_PAINT );
	const Material CHROME = MakeMaterial( 0xe4e5e8, 1.0f, 0.06f, PATTERN_CHROME );
	const Material EXHAUST = MakeMaterial( 0xdcdde0, 1.0f, 0.1f, PATTERN_EXHAUST );
	const Material ALLOY = MakeMaterial( 0xbfc1c4, 1.0f, 0.3f, PATTERN_BRUSHED );
	const Material BLOCK = MakeMaterial( 0x5a5c60, 0.9f, 0.55f, PATTERN_CAST );
	const Material BLACK = MakeMaterial( 0x161618, 0.0f, 0.6f, PATTERN_RUBBER );
	const Material SOOT = MakeMaterial( 0x0b0b0b, 0.0f, 0.95f, PATTERN_PLAIN );
	const Material STEEL = MakeMaterial( 0x9a9ca0, 1.0f, 0.35f, PATTERN_BRUSHED );
	const Material SPRING = MakeMaterial( 0xf2c418, 0.3f, 0.35f, PATTERN_PAINT );
	const Material SUIT = MakeMaterial( superLeague ? 0xd8d8d0 : 0x2a3a8c, 0.0f, 0.9f, PATTERN_PADDING );
	const Material HELMET = MakeMaterial( 0xf4f4f0, 0.1f, 0.25f, PATTERN_PAINT );
	const Material VISOR = MakeMaterial( 0x0e1116, 0.0f, 0.04f, PATTERN_VISOR );
	const Material CARBON = MakeMaterial( 0x1a1b1e, 0.2f, 0.3f, PATTERN_CARBON );
	const Material PAD = MakeMaterial( 0x1c1c1e, 0.0f, 0.65f, PATTERN_PADDING );
	const Material REDLIGHT = MakeMaterial( 0xff2a1a, 0.0f, 0.3f, PATTERN_GLOW );

	ModelBuilder b;

	// Where the wheels are: the classic car's corners (z at +-L/2), on the ground. As in Models/car.glb:
	// the front tyres' inner sides are the classic car's (x = W/4), but they're narrower
	const float frontR = 24.0f, rearR = 35.0f, frontWidth = 24.0f;
	car.wheelCentre[0] = V( -56.0f, CAR_GROUND + frontR, 128.0f );
	car.wheelCentre[1] = V( 56.0f, CAR_GROUND + frontR, 128.0f );
	car.wheelCentre[2] = V( -59.0f, CAR_GROUND + rearR, -128.0f );
	car.wheelCentre[3] = V( 59.0f, CAR_GROUND + rearR, -128.0f );
	car.wheelRadius[0] = car.wheelRadius[1] = frontR;
	car.wheelRadius[2] = car.wheelRadius[3] = rearR;

	// Everything but the wheels, the suspension and the spoiler leans
	const V axle( 0.0f, CAR_GROUND + frontR, 128.0f );
	const glm::mat4 level = b.transform;
	const glm::mat4 lean = glm::translate( glm::rotate( glm::translate( level, axle ), HIGH_RAKE, V( 1, 0, 0 ) ), -axle );
	b.transform = lean;

	// The tub: painted below the beltline, a white deck on top
	std::vector<std::vector<V> > rings;
	for (size_t i = 0; i < sizeof(TUB) / sizeof(TUB[0]); i++)
		rings.push_back( TubRing( TUB[i] ) );
	// RoundedRect starts at the right side going up: the deck is from part way up the right-hand
	// top corner to part way down the left-hand one
	const int deckFirst = 2, deckCount = 2 * (CORNER + 1) - 3;
	b.LoftPart( rings, 6, DECK, deckFirst, deckCount );
	b.LoftPart( rings, 6, BODY, deckFirst + deckCount - 1, RING - deckCount + 2 );
	b.Polygon( rings.front(), BODY );
	b.Polygon( rings.back(), BODY );
	b.Polygon( RoundedRect( 15.5f, 5.0f, 4.5f, 174.2f, CORNER, -19.0f ), SOOT );		// the mouth

	// The cockpit opening: a padded rim, and the dark inside
	{
		std::vector<V> rim = RoundedRect( 24.0f, 22.0f, 9.0f, 0.0f, 6 );
		std::vector<V> path, hole;
		for (size_t i = 0; i < rim.size(); i++)
		{
			// in the deck's plane: x across, z along (centre z = -12), just above the top
			float z = -12.0f + rim[i].y;
			float top = 18.0f + (z + 35.0f) / 55.0f * 5.0f;
			path.push_back( V( rim[i].x, top + 0.8f, z ) );
			hole.push_back( V( rim[i].x * 0.97f, top + 0.3f, -12.0f + rim[i].y * 0.97f ) );
		}
		path.push_back( path[0] );
		b.Tube( path, 2.2f, 10, PAD );
		b.Polygon( hole, MakeMaterial( 0x0c0c0d, 0.0f, 0.9f ) );
	}

	// The driver: helmet and visor, shoulders, arms to the steering wheel
	b.Ellipsoid( V( 0, 47, -8 ), V( 12.0f, 13.0f, 13.5f ), HELMET, 32, 20 );
	b.Surface( 20, 8, []( float u, float v )
	{
		float a = (u - 0.5f) * 2.3f, e = -0.25f + v * 0.55f;
		return V( 0, 47, -8 ) + V( sinf( a ) * cosf( e ) * 12.35f, sinf( e ) * 13.3f, cosf( a ) * cosf( e ) * 13.85f );
	}, VISOR, false );
	b.Surface( 24, 3, []( float u, float v )		// a stripe over the top of the helmet
	{
		float a = -0.15f + u * PI * 0.9f, side = (v - 0.5f) * 0.18f;
		return V( 0, 47, -8 ) + V( sinf( side ) * 12.1f, sinf( a ) * 13.08f * cosf( side ), -cosf( a ) * 13.58f * cosf( side ) );
	}, MakeMaterial( PAINT, 0.45f, 0.3f, PATTERN_PAINT ), false );
	b.RoundedBox( V( 0, 26, -14 ), V( 15, 8, 9 ), 6.0f, SUIT );
	for (int s = -1; s <= 1; s += 2)
	{
		b.CurvedTube( { V( s * 13.0f, 29, -12 ), V( s * 17.0f, 22, 0 ), V( s * 12.0f, 27, 12 ), V( s * 8.0f, 31, 17 ) }, 4, 3.4f, 12, SUIT, false, false, 2.8f );
		b.Ellipsoid( V( s * 8.0f, 31, 17 ), V( 2.8f, 2.8f, 3.2f ), BLACK, 12, 8 );
	}
	// steering wheel and column
	{
		std::vector<V> wheel;
		for (int s = 0; s <= 36; s++)
		{
			float a = s * 2 * PI / 36;
			wheel.push_back( V( 8.5f * cosf( a ), 31.0f + 8.5f * sinf( a ) * 0.95f, 18.0f + 8.5f * sinf( a ) * 0.3f ) );
		}
		b.Tube( wheel, 1.3f, 10, BLACK );
		b.Tube( { V( 0, 31, 18.5f ), V( 0, 24, 40 ) }, 1.2f, 10, STEEL );
	}

	// Seat back and headrest behind the driver
	b.RoundedBox( V( 0, 30, -26 ), V( 17, 14, 3 ), 2.5f, CARBON );

	// The roll cage
	const float cage = 2.2f;
	b.CurvedTube( { V( -30, 16, -33 ), V( -29, 52, -35 ), V( -22, 70, -36 ), V( 22, 70, -36 ), V( 29, 52, -35 ), V( 30, 16, -33 ) }, 8, cage, 12, CAGE );
	b.CurvedTube( { V( -32, 21, 40 ), V( -30, 50, 41 ), V( -23, 69, 42 ), V( 23, 69, 42 ), V( 30, 50, 41 ), V( 32, 21, 40 ) }, 8, cage, 12, CAGE );
	for (int s = -1; s <= 1; s += 2)
	{
		b.Tube( { V( s * 23.5f, 69.6f, -36 ), V( s * 23.5f, 69.2f, 42 ) }, cage, 12, CAGE );					// top rails
		b.Tube( { V( s * 24.0f, 66, -37 ), V( s * 21.0f, 7, -120 ) }, cage * 0.9f, 12, CAGE );				// rear stays
		b.CurvedTube( { V( s * 31.5f, 22, 41 ), V( s * 28.5f, 8, 62 ), V( s * 26.0f, -6, 98 ), V( s * 18.0f, -8, 116 ) }, 6, cage * 0.9f, 12, CAGE );	// front bars
		b.CurvedTube( { V( s * 31.0f, -10, -100 ), V( s * 37.0f, -7, -84 ), V( s * 37.5f, -6, 0 ), V( s * 37.0f, -7, 50 ), V( s * 30.5f, -10, 64 ) }, 6, 2.0f, 12, CHROME );	// nerf bars
		b.Polygon( { V( s * 33.2f, -14, -60 ), V( s * 33.2f, 8, -60 ), V( s * 33.4f, 8, 10 ), V( s * 33.4f, -14, 10 ) }, CARBON );		// side panel
	}
	b.Tube( { V( -28, 20, -33.5f ), V( 23, 68, -36 ) }, cage * 0.9f, 12, CAGE );		// diagonal
	b.Tube( { V( -30.6f, 36, 40.5f ), V( 30.6f, 36, 40.5f ) }, cage * 0.9f, 12, CAGE );	// the bar over the dashboard
	// padding on the main hoop behind the helmet
	b.Tube( { V( -14, 69.5f, -36 ), V( 14, 69.5f, -36 ) }, 4.0f, 14, PAD, true, true );

	// The rear bumper
	b.CurvedTube( { V( -22, -14, -146 ), V( -20, -10, -160 ), V( 0, -9, -164 ), V( 20, -10, -160 ), V( 22, -14, -146 ) }, 6, 1.8f, 12, CHROME, true, true );
	b.transform = level;
	// A low spoiler: an upside-down wing section (it pushes down), its trailing edge raised, a little
	// above the rear tyres' tops and as wide as they are, on two pylons from the tail
	{
		const float chord = 34.0f, span = 81.0f, lead = -112.0f, tilt = 0.22f;
		const float base = car.wheelCentre[2].y + rearR + 12.0f;
		auto aerofoil = [&]( float x )
		{
			std::vector<V> ring;
			const int N = 28;
			for (int k = 0; k < N; k++)
			{
				// round the section: along the top from the trailing edge to the leading edge, then back underneath
				float a = k * 2 * PI / N;
				float s = 0.5f * (1.0f + cosf( a ));		// 1 at the trailing edge, 0 at the leading edge
				float thick = 5.0f * 0.13f * chord * (0.2969f * sqrtf( s ) - 0.126f * s - 0.3516f * s * s + 0.2843f * s * s * s - 0.1036f * s * s * s * s);
				float camber = -0.05f * chord * 4.0f * s * (1.0f - s);
				float y = camber + (k < N / 2 ? thick : -thick);
				float along = s * chord;
				ring.push_back( V( x, base + y + along * sinf( tilt ), lead - along * cosf( tilt ) ) );
			}
			return ring;
		};
		std::vector<std::vector<V> > wing = { aerofoil( -span ), aerofoil( span ) };
		b.Loft( wing, 2, BODY );
		b.Polygon( wing[0], BODY );
		b.Polygon( wing[1], BODY );
		// a small lip along the trailing edge
		V te( 0.0f, base + chord * sinf( tilt ), lead - chord * cosf( tilt ) );
		b.RoundedBox( te + V( 0.0f, 1.2f, 0.4f ), V( span - 0.5f, 1.3f, 0.35f ), 0.3f, CARBON, 1 );
		// end plates, down to the tail's sides
		for (int s = -1; s <= 1; s += 2)
		{
			float x = s * (span + 0.8f);
			b.RoundedBox( V( x, base + 3.0f, lead - chord * 0.5f - 1.0f ), V( 0.7f, 4.5f, chord * 0.5f + 2.0f ), 0.6f, BODY, 2 );
		}
		// two pylons down onto the tail
		for (int s = -1; s <= 1; s += 2)
			b.RoundedBox( V( s * 16.0f, base - 12.5f, lead - chord * 0.5f ), V( 1.0f, 13.5f, 8.0f ), 0.8f, CARBON, 1 );
	}

	b.transform = lean;
	// tail lights
	b.Ellipsoid( V( -10, -4, -151.5f ), V( 3.2f, 2.0f, 1.0f ), REDLIGHT, 12, 6 );
	b.Ellipsoid( V( 10, -4, -151.5f ), V( 3.2f, 2.0f, 1.0f ), REDLIGHT, 12, 6 );

	std::vector<V> flameAt, flameDir;
	// The engine: a V8 in front of the driver, with a blower and eight chrome stacks, and headers
	// sweeping up and back each side
	b.RoundedBox( V( 0, 14, 95 ), V( 15, 9, 30 ), 3.5f, BLOCK );
	for (int s = -1; s <= 1; s += 2)
	{
		glm::mat4 saved = b.transform;
		b.transform = glm::rotate( glm::translate( saved, V( s * 10.5f, 25, 95 ) ), -s * 0.5f, V( 0, 0, 1 ) );
		b.RoundedBox( V( 0 ), V( 5.5f, 3.2f, 27 ), 2.2f, MakeMaterial( superLeague ? 0x202028 : 0x8c1218, 0.3f, 0.55f, PATTERN_CAST ) );	// rocker covers, crinkle finish
		b.transform = saved;
	}
	b.RoundedBox( V( 0, 30, 93 ), V( 8.5f, 5.0f, 19 ), 2.0f, ALLOY );		// the blower
	for (int i = 0; i < 6; i++)
		b.RoundedBox( V( 0, 30, 77.0f + i * 6.4f ), V( 9.0f, 5.4f, 0.5f ), 0.4f, ALLOY, 1 );	// its ribs
	b.RoundedBox( V( 0, 36.5f, 93 ), V( 9.5f, 1.6f, 14 ), 1.0f, ALLOY );	// injector plate
	for (int row = 0; row < 4; row++)
		for (int s = -1; s <= 1; s += 2)
		{
			V at( s * 4.6f, 38.0f, 84.0f + row * 6.0f );
			b.Lathe( { glm::vec2( 1.9f, 0.0f ), glm::vec2( 1.8f, 4.0f ), glm::vec2( 2.2f, 6.0f ), glm::vec2( 2.9f, 7.0f ), glm::vec2( 2.6f, 7.4f ),
					   glm::vec2( 1.6f, 6.8f ) }, at, V( 0, 1, 0 ), 16, CHROME );
		}
	// the belt drive at the front
	b.Lathe( { glm::vec2( 0.0f, 0.0f ), glm::vec2( 5.5f, 0.0f ), glm::vec2( 5.5f, 2.5f ), glm::vec2( 0.0f, 2.5f ) }, V( 0, 30, 112 ), V( 0, 0, 1 ), 24, ALLOY );
	b.Lathe( { glm::vec2( 0.0f, 0.0f ), glm::vec2( 5.0f, 0.0f ), glm::vec2( 5.0f, 2.5f ), glm::vec2( 0.0f, 2.5f ) }, V( 0, 12, 126 ), V( 0, 0, 1 ), 24, ALLOY );
	b.Tube( { V( -5.6f, 30, 113 ), V( -5.2f, 12, 127 ) }, 0.9f, 6, BLACK );
	b.Tube( { V( 5.6f, 30, 113 ), V( 5.2f, 12, 127 ) }, 0.9f, 6, BLACK );
	for (int s = -1; s <= 1; s += 2)
	{
		// spark plug leads, from the distributor at the back of the engine
		for (int i = 0; i < 4; i++)
			b.CurvedTube( { V( 0, 26, 64 ), V( s * 7.0f, 25, 72.0f + i * 4 ), V( s * 14.0f, 21, 78.0f + i * 14 ) }, 4, 0.45f, 6,
						  MakeMaterial( 0xd02020, 0.0f, 0.5f, PATTERN_RUBBER ) );
		for (int i = 0; i < 4; i++)
		{
			float z = 74.0f + i * 14.0f;
			std::vector<V> pipe = SmoothPath( { V( s * 14.5f, 10, z ), V( s * 21.0f, 11, z ), V( s * 26.0f, 17, z - 3 ),
												V( s * (28.0f + i * 0.4f), 27, z - 10 ), V( s * (29.0f + i * 0.5f), 38.0f + i * 1.0f, z - 19 ) }, 6 );
			b.Tube( pipe, 2.0f, 14, EXHAUST, false, false, 2.7f );
			// the open end, black inside
			glm::vec3 end = pipe.back(), dir = glm::normalize( pipe.back() - pipe[pipe.size() - 2] );
			b.Tube( { end - dir * 3.0f, end - dir * 0.1f }, 2.3f, 14, SOOT, true, false );
			flameAt.push_back( V( lean * glm::vec4( end - dir * 0.8f, 1.0f ) ) );
			flameDir.push_back( V( lean * glm::vec4( dir, 0.0f ) ) );
		}
		b.RoundedBox( V( s * 15.5f, 10, 95 ), V( 1.2f, 3.5f, 28 ), 1.0f, ALLOY );		// header flange
	}
	b.Tube( { V( 0, 7, 64 ), V( 0, -16, -110 ) }, 3.0f, 12, STEEL );		// the propshaft tunnel
	b.transform = level;
	BuildFlames( car.flame, flameAt, flameDir, 2.5f, 20.0f );

	// Suspension: wishbones and coil-overs at the front, a live axle at the back
	for (int w = 0; w < 4; w++)
	{
		V c = car.wheelCentre[w];
		float s = c.x < 0 ? -1.0f : 1.0f;
		bool front = w < 2;
		float hub = s * (front ? 41.0f : 37.0f);
		if (front)
		{
			b.Tube( { V( s * 21.4f, -20, c.z - 16 ), V( hub, c.y - 7, c.z ), V( s * 17.5f, -20, c.z + 14 ) }, 1.3f, 8, STEEL );
			b.Tube( { V( s * 22.0f, -7, c.z - 16 ), V( hub, c.y + 8, c.z ), V( s * 15.9f, -7, c.z + 14 ) }, 1.2f, 8, STEEL );
			b.RoundedBox( V( hub - s * 1.5f, c.y, c.z ), V( 2.0f, 9.0f, 3.0f ), 1.2f, BLOCK );		// upright
			b.Tube( { V( hub - s * 2.0f, c.y, c.z ), V( hub + s * 4.0f, c.y, c.z ) }, 2.2f, 12, STEEL, false, true );	// stub axle
		}
		else
		{
			b.Tube( { V( s * 18.0f, c.y, c.z ), V( hub + s * 4.0f, c.y, c.z ) }, 3.2f, 14, BLOCK, false, true );		// axle tube
			b.Tube( { V( s * 22.0f, -13, c.z + 30 ), V( s * 30.0f, c.y - 6, c.z + 2 ) }, 1.4f, 8, STEEL );					// trailing link
		}
		// coil-over: damper body, rod, and the spring round it
		V top( s * 24.0f, front ? 10.2f : 22.4f, c.z + (front ? -5.0f : 9.0f) ), bottom( hub - s * 4.0f, c.y - 2.0f, c.z + (front ? -2.0f : 4.0f) );
		V along = glm::normalize( bottom - top );
		float length = glm::length( bottom - top );
		b.Tube( { top, top + along * (length * 0.55f) }, 1.7f, 12, MakeMaterial( 0x2b2c30, 0.6f, 0.4f, PATTERN_PLAIN ), true, true );
		b.Tube( { top + along * (length * 0.5f), bottom }, 0.8f, 8, CHROME, false, true );
		{
			V side = glm::normalize( glm::cross( along, V( 0, 0, 1 ) ) ), other = glm::cross( along, side );
			std::vector<V> coil;
			for (int k = 0; k <= 7 * 16; k++)
			{
				float t = k / (7.0f * 16.0f), a = k * 2 * PI / 16;
				coil.push_back( top + along * (length * (0.1f + 0.8f * t)) + (side * cosf( a ) + other * sinf( a )) * 3.0f );
			}
			b.Tube( coil, 0.6f, 6, SPRING );
		}
		// brake caliper, not turning with the wheel
		b.RoundedBox( V( c.x - s * 3.0f, c.y + car.wheelRadius[w] * 0.42f, c.z - car.wheelRadius[w] * 0.25f ), V( 2.2f, 3.0f, 4.5f ), 1.2f,
					  MakeMaterial( 0xd8a020, 0.4f, 0.4f, PATTERN_PAINT ) );
	}
	b.Ellipsoid( V( 0, car.wheelCentre[2].y, -128 ), V( 11, 10, 10 ), BLOCK, 20, 12 );		// the differential

	// Block light from the wheels too, then take them out again: they're drawn on their own
	size_t own = b.vertices.size();
	for (int w = 0; w < 4; w++)
	{
		V c = car.wheelCentre[w];
		float r = car.wheelRadius[w], width = w < 2 ? frontWidth : 40.0f;
		b.Lathe( { glm::vec2( 0.0f, -width / 2 ), glm::vec2( r, -width / 2 ), glm::vec2( r, width / 2 ), glm::vec2( 0.0f, width / 2 ) }, c, V( 1, 0, 0 ), 24, BLACK );
	}
	b.BakeOcclusion( 40.0f );
	b.vertices.resize( own );
	car.body.swap( b.vertices );

	ModelBuilder f;
	BuildWheel( f, frontR, frontWidth, true );
	f.BakeOcclusion( 12.0f );
	car.frontWheel.swap( f.vertices );
	ModelBuilder r;
	BuildWheel( r, rearR, 40.0f, false );
	r.BakeOcclusion( 12.0f );
	car.rearWheel.swap( r.vertices );
}
