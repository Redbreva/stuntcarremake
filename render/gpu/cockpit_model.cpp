/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

#include <math.h>
#include <glm/gtc/matrix_transform.hpp>
#include "render/gpu/cockpit_model.h"
#include "render/gpu/car_model.h"

namespace {

const float PI = 3.14159265358979f;
typedef glm::vec3 V;

// The classic picture's layout, as heights and widths seen from the eye: the frame's inner edge
// at the top (16 of the Amiga's 200 lines) and the dashboard's top edge (153 lines), and the
// opening's sides (41 and 279 of 320 pixels, 4:3); tan(22.5 degrees), the view's half height
const float VIEW = 0.41421356f;
const float TOP = 1.0f - 2.0f * 16.0f / 200.0f, DASH = 1.0f - 2.0f * 153.0f / 200.0f;
const float SIDE = (279.0f - 41.0f) / 320.0f * (4.0f / 3.0f);

}

// The labels under the middle of two dials, as glowing strokes from x, y to x, y (in cm, x to the
// right, y up, from the dial's middle; its marks are 1.46 to 1.85 out): "RPM" on the rev counter,
// two mountain peaks on the altimeter. The same as in Models/src/build_cockpit.py.
static const float REVS_LABEL[][4] =
{
	// R
	{ -0.71f, -1.35f, -0.71f, -0.75f }, { -0.71f, -0.75f, -0.33f, -0.75f }, { -0.33f, -0.75f, -0.33f, -1.05f },
	{ -0.33f, -1.05f, -0.71f, -1.05f }, { -0.59f, -1.05f, -0.33f, -1.35f },
	// P
	{ -0.19f, -1.35f, -0.19f, -0.75f }, { -0.19f, -0.75f, 0.19f, -0.75f }, { 0.19f, -0.75f, 0.19f, -1.05f },
	{ 0.19f, -1.05f, -0.19f, -1.05f },
	// M
	{ 0.33f, -1.35f, 0.33f, -0.75f }, { 0.33f, -0.75f, 0.52f, -1.05f }, { 0.52f, -1.05f, 0.71f, -0.75f },
	{ 0.71f, -0.75f, 0.71f, -1.35f }
};
static const float HEIGHT_LABEL[][4] =
{
	{ -0.8f, -1.35f, -0.3f, -0.7f }, { -0.3f, -0.7f, 0.05f, -1.08f }, { 0.05f, -1.08f, 0.35f, -0.85f },
	{ 0.35f, -0.85f, 0.8f, -1.35f }, { -0.8f, -1.35f, 0.8f, -1.35f }
};

// The lap-time display's labels, the same way (from the bottom middle of each word): "LAP" above it,
// "LAST" below. The same as in Models/src/build_cockpit.py
static const float LAP_LABEL[][4] =
{
	{ -0.71f, 0.6f, -0.71f, 0.0f }, { -0.71f, 0.0f, -0.33f, 0.0f }, { -0.19f, 0.0f, 0.0f, 0.6f }, { 0.0f, 0.6f, 0.19f, 0.0f },
	{ -0.11f, 0.22f, 0.11f, 0.22f }, { 0.33f, 0.0f, 0.33f, 0.6f }, { 0.33f, 0.6f, 0.71f, 0.6f }, { 0.71f, 0.6f, 0.71f, 0.3f },
	{ 0.71f, 0.3f, 0.33f, 0.3f }
};
static const float LAST_LABEL[][4] =
{
	{ -0.97f, 0.6f, -0.97f, 0.0f }, { -0.97f, 0.0f, -0.59f, 0.0f }, { -0.45f, 0.0f, -0.26f, 0.6f }, { -0.26f, 0.6f, -0.07f, 0.0f },
	{ -0.37f, 0.22f, -0.15f, 0.22f }, { 0.45f, 0.6f, 0.07f, 0.6f }, { 0.07f, 0.6f, 0.07f, 0.3f }, { 0.07f, 0.3f, 0.45f, 0.3f },
	{ 0.45f, 0.3f, 0.45f, 0.0f }, { 0.45f, 0.0f, 0.07f, 0.0f }, { 0.59f, 0.6f, 0.97f, 0.6f }, { 0.78f, 0.6f, 0.78f, 0.0f }
};

void BuildCockpitModel( CockpitModel &c, bool superLeague )
{
	const unsigned FRAME_PAINT = superLeague ? 0x6f6fc0 : 0x8f1d22;
	const unsigned PANEL_PAINT = superLeague ? 0x2c58b8 : 0x2a5fc4;
	const Material FRAME = MakeMaterial( FRAME_PAINT, 0.5f, 0.3f, PATTERN_PAINT );
	const Material FRAME_TOP = MakeMaterial( FRAME_PAINT, 0.5f, 0.3f, PATTERN_FRAME );
	const Material PANEL = MakeMaterial( PANEL_PAINT, 0.45f, 0.32f, PATTERN_PAINT );
	const Material PAD = MakeMaterial( 0x19191b, 0.0f, 0.62f, PATTERN_PADDING );
	const Material CARBON = MakeMaterial( 0x16171a, 0.2f, 0.3f, PATTERN_CARBON );
	const Material CHROME = MakeMaterial( 0xe4e5e8, 1.0f, 0.06f, PATTERN_CHROME );
	const Material EXHAUST = MakeMaterial( 0xdcdde0, 1.0f, 0.1f, PATTERN_EXHAUST );
	const Material ALLOY = MakeMaterial( 0xbfc1c4, 1.0f, 0.28f, PATTERN_BRUSHED );
	const Material BLOCK = MakeMaterial( 0x55575b, 0.9f, 0.55f, PATTERN_CAST );
	const Material STEEL = MakeMaterial( 0x9a9ca0, 1.0f, 0.35f, PATTERN_BRUSHED );
	const Material SOOT = MakeMaterial( 0x0b0b0b, 0.0f, 0.95f );
	const Material BLACK = MakeMaterial( 0x141416, 0.0f, 0.6f, PATTERN_RUBBER );
	const Material SPRING = MakeMaterial( 0xf2c418, 0.3f, 0.35f, PATTERN_PAINT );
	const Material DISPLAY = MakeMaterial( 0x0a1418, 0.0f, 0.05f, PATTERN_DISPLAY );

	ModelBuilder b;

	// The frame: a padded, painted hoop round the view, its inner edge where the classic one's is
	const float fz = 62.0f;
	const float tube = 2.4f;
	float top = TOP * VIEW * fz + tube, side = SIDE * VIEW * fz + tube, dash = DASH * VIEW * fz;
	const float corner = 9.0f;
	// the top bar, straight, on its own: the damage shows along it (u along, 0 at the left)
	b.Tube( { V( -side + corner, top, fz ), V( side - corner, top, fz ) }, tube, 20, FRAME_TOP );
	for (int s = -1; s <= 1; s += 2)
	{
		std::vector<V> pillar;
		for (int k = 0; k <= 8; k++)
		{
			float a = k * (PI / 2) / 8;
			pillar.push_back( V( s * (side - corner + corner * sinf( a )), top - corner + corner * cosf( a ), fz ) );
		}
		pillar.push_back( V( s * side, dash + 2.0f, fz ) );
		pillar.push_back( V( s * (side + 2.0f), dash - 14.0f, fz - 4.0f ) );
		b.Tube( pillar, tube, 20, FRAME );
		// the roll cage's bars going back and out from the top corners, past the driver's shoulders,
		// welded on at the middle of each corner's bend
		const float bend = 0.70710678f;
		V joint( s * (side - corner + corner * bend), top - corner + corner * bend, fz );
		b.CurvedTube( { joint, joint + V( s * 2.0f, 1.0f, -6.0f ), V( s * (side + 18.0f), top - 4.0f, fz - 22.0f ),
						V( s * (side + 40.0f), top - 18.0f, 10.0f ), V( s * (side + 52.0f), -40.0f, -20.0f ) }, 6, tube * 0.95f, 16, FRAME );
		b.Ellipsoid( joint, V( tube * 1.18f ), FRAME, 20, 12 );
		// and a lower bar along the side of the cockpit
		b.CurvedTube( { V( s * (side + 1.0f), dash - 6.0f, fz - 3.0f ), V( s * (side + 20.0f), dash - 8.0f, fz - 18.0f ),
						V( s * (side + 38.0f), dash - 10.0f, 0.0f ), V( s * (side + 42.0f), dash - 12.0f, -40.0f ) }, 6, tube * 0.9f, 16, FRAME );
	}

	// bolts where the frame meets the dashboard
	for (int s = -1; s <= 1; s += 2)
		for (int k = 0; k < 2; k++)
			b.Lathe( { glm::vec2( 0.0f, 0.0f ), glm::vec2( 1.2f, 0.0f ), glm::vec2( 1.2f, 0.8f ), glm::vec2( 0.0f, 0.9f ) },
					 V( s * (side - 2.5f), dash - 3.0f - k * 4.0f, fz - tube - 0.3f ), V( 0, 0, -1 ), 6, CHROME );

	// The scuttle: the body in front of the dashboard, painted, curving down to the engine
	{
		std::vector<std::vector<V> > rings;
		const float zs[5] = { fz - 4.0f, fz + 8.0f, fz + 30.0f, fz + 55.0f, fz + 80.0f };
		const float lift[5] = { 0.0f, -1.5f, -6.0f, -13.0f, -20.0f };
		for (int i = 0; i < 5; i++)
		{
			std::vector<V> ring;
			for (int k = 0; k <= 24; k++)
			{
				float x = -1.0f + 2.0f * k / 24.0f;
				float width = side + 30.0f - i * 4.0f;
				float hump = 1.0f - x * x;
				ring.push_back( V( x * width, dash - 1.0f + lift[i] - (1.0f - hump) * 9.0f, zs[i] ) );
			}
			rings.push_back( ring );
		}
		b.LoftPart( rings, 5, PANEL, 0, 25 );
	}

	// The dashboard: a padded roll along its top, then a carbon panel sloping down towards the
	// driver, with the display in the middle and smaller dials each side
	const float dz = fz - 4.0f, dTop = DASH * VIEW * dz;
	// the frame's bottom bar, along the dashboard's top, as the classic frame's
	b.Tube( { V( -side - 4.0f, dTop + 0.6f, dz + 1.2f ), V( side + 4.0f, dTop + 0.6f, dz + 1.2f ) }, tube * 0.9f, 20, FRAME, true, true );
	auto panel = [&]( float x, float y )		// a point on the panel: x across, y down from its top (0 to 1)
	{
		return V( x, dTop - 1.2f - y * 8.5f, dz - 0.6f - y * 7.0f );
	};
	b.Surface( 24, 6, [&]( float u, float v ) { return panel( (u * 2.0f - 1.0f) * (side + 8.0f), v ); }, CARBON, false, 14.0f, 1.2f );
	// and below it, out of sight, down to the floor
	b.Surface( 6, 2, [&]( float u, float v ) { return panel( (u * 2.0f - 1.0f) * (side + 8.0f), 1.0f ) + V( 0.0f, -v * 20.0f, 0.0f ); }, CARBON, false );
	// the display: its glass slightly in front of the panel, in a chrome bezel
	const float dw = side * 0.62f;
	b.Surface( 1, 1, [&]( float u, float v )
	{
		V p = panel( (u * 2.0f - 1.0f) * dw, 0.1f + v * 0.62f );
		return p + V( 0.0f, 0.15f, -0.25f );
	}, DISPLAY, false, 1.0f, 0.5f );		// the instruments texture's top half (the lap times have the bottom)
	{
		std::vector<V> bezel = { panel( -dw - 0.5f, 0.07f ), panel( dw + 0.5f, 0.07f ), panel( dw + 0.5f, 0.76f ), panel( -dw - 0.5f, 0.76f ), panel( -dw - 0.5f, 0.07f ) };
		for (size_t i = 0; i < bezel.size(); i++)
			bezel[i] += V( 0.0f, 0.2f, -0.35f );
		b.Tube( bezel, 0.3f, 8, CHROME );
	}
	c.display[0] = glm::vec2( 0.0f, 0.0f );
	c.display[1] = glm::vec2( 1.0f, 1.0f );
	// small round gauges and switches either side
	for (int s = -1; s <= 1; s += 2)
	{
		for (int k = 0; k < 2; k++)
		{
			V at = panel( s * (dw + 3.6f + k * 5.4f), 0.36f ) + V( 0.0f, 0.1f, -0.2f );
			V normal = glm::normalize( glm::cross( panel( 1.0f, 0.0f ) - panel( 0.0f, 0.0f ), panel( 0.0f, 1.0f ) - panel( 0.0f, 0.0f ) ) );
			if (normal.z > 0.0f) normal = -normal;
			if (s < 0 && k == 1)
			{
				// In place of a fourth dial, the lap times on a red LED display: a black housing standing out
				// from the panel, its glass (showing part of the instruments texture, LAP_TEXTURE) in a chrome
				// bezel, with "LAP" above and "LAST" below
				const V right( 1.0f, 0.0f, 0.0f ), up = glm::normalize( panel( 0.0f, 0.0f ) - panel( 0.0f, 1.0f ) );
				V middle = at + right * LAP_SHIFT;
				// a box on the panel: its middle across, up and out from the display's middle, its half sizes
				// (built flat and turned onto the panel)
				auto onPanelBox = [&]( float x, float y, float out, const V &half, float radius, const Material &m )
				{
					ModelBuilder h;
					h.RoundedBox( V( 0.0f ), half, radius, m, 2 );
					glm::mat4 onPanel( glm::vec4( -right, 0.0f ), glm::vec4( up, 0.0f ), glm::vec4( normal, 0.0f ),
									   glm::vec4( middle + right * x + up * y + normal * out, 1.0f ) );
					for (ModelVertex v : h.vertices)
					{
						glm::vec3 p = glm::vec3( onPanel * glm::vec4( v.x, v.y, v.z, 1.0f ) ), n = glm::mat3( onPanel ) * glm::vec3( v.nx, v.ny, v.nz );
						v.x = p.x; v.y = p.y; v.z = p.z;
						v.nx = n.x; v.ny = n.y; v.nz = n.z;
						b.vertices.push_back( v );
					}
				};
				onPanelBox( 0.0f, 0.0f, 0.3f, V( LAP_HALF_W + 0.5f, LAP_HALF_H + 0.5f, 0.3f ), 0.15f, BLACK );
				size_t first = b.vertices.size();
				b.Surface( 1, 1, [&]( float u, float v )
				{
					return middle + normal * 0.61f + right * ((u * 2.0f - 1.0f) * LAP_HALF_W) + up * ((1.0f - v * 2.0f) * LAP_HALF_H);
				}, DISPLAY, false );
				for (size_t i = first; i < b.vertices.size(); i++)
				{
					ModelVertex &m = b.vertices[i];
					float x = LAP_TEXTURE[0] + m.u * (LAP_TEXTURE[2] - LAP_TEXTURE[0]);
					float y = LAP_TEXTURE[1] + m.v * (LAP_TEXTURE[3] - LAP_TEXTURE[1]);
					m.u = x / INSTRUMENTS_WIDTH;
					m.v = y / INSTRUMENTS_HEIGHT;
				}
				// the bezel: four straight chrome bars round the glass (a tube round the corners would twist
				// along the sides)
				const float bw = LAP_HALF_W + 0.25f, bh = LAP_HALF_H + 0.25f;
				onPanelBox( 0.0f, bh, 0.68f, V( LAP_HALF_W + 0.5f, 0.25f, 0.225f ), 0.18f, CHROME );
				onPanelBox( 0.0f, -bh, 0.68f, V( LAP_HALF_W + 0.5f, 0.25f, 0.225f ), 0.18f, CHROME );
				onPanelBox( bw, 0.0f, 0.68f, V( 0.25f, LAP_HALF_H + 0.5f, 0.225f ), 0.18f, CHROME );
				onPanelBox( -bw, 0.0f, 0.68f, V( 0.25f, LAP_HALF_H + 0.5f, 0.225f ), 0.18f, CHROME );
				auto word = [&]( const float (*strokes)[4], int count, float y )
				{
					for (int i = 0; i < count; i++)
					{
						V from = middle + normal * 0.25f + right * strokes[i][0] + up * (strokes[i][1] + y);
						V to = middle + normal * 0.25f + right * strokes[i][2] + up * (strokes[i][3] + y);
						b.Tube( { from, to }, 0.035f, 6, MakeMaterial( 0xc8d8dc, 0.0f, 0.4f, PATTERN_GLOW ), true, true );
					}
				};
				word( LAP_LABEL, sizeof(LAP_LABEL) / sizeof(LAP_LABEL[0]), LAP_HALF_H + 0.75f );
				word( LAST_LABEL, sizeof(LAST_LABEL) / sizeof(LAST_LABEL[0]), -LAP_HALF_H - 1.35f );
				continue;
			}
			b.Lathe( { glm::vec2( 0.0f, 0.0f ), glm::vec2( 2.0f, 0.0f ), glm::vec2( 2.3f, 0.35f ), glm::vec2( 2.3f, 0.6f ), glm::vec2( 2.0f, 0.7f ) },
					 at, normal, 24, CHROME );
			b.Lathe( { glm::vec2( 0.0f, 0.62f ), glm::vec2( 1.95f, 0.62f ) }, at, normal, 24, MakeMaterial( 0x0d1012, 0.0f, 0.05f, PATTERN_VISOR ) );
			// the needles: three dials have the game's (CockpitNeedle), one is for show. The game's speed,
			// right of the display: straight up at the green mark for the normal one. The engine's revs,
			// left: from bottom left round to the red marks. The car's height, right outside: from the
			// amber mark at half past seven (the ground) to half past three (the track's highest road),
			// then into the red for jumps
			int which = s > 0 ? (k == 0 ? NEEDLE_SPEED : NEEDLE_HEIGHT) : (k == 0 ? NEEDLE_REVS : -1);
			if (which >= 0)
			{
				const V right( 1.0f, 0.0f, 0.0f ), up = glm::normalize( panel( 0.0f, 0.0f ) - panel( 0.0f, 1.0f ) );
				auto mark = [&]( float degrees, bool big, unsigned colour )
				{
					float a = degrees * PI / 180.0f;
					V out = right * sinf( a ) + up * cosf( a );
					b.Tube( { at + normal * 0.66f + out * (big ? 1.3f : 1.46f), at + normal * 0.66f + out * 1.85f }, big ? 0.14f : 0.06f, 6,
							MakeMaterial( colour, 0.0f, 0.4f, PATTERN_GLOW ), true, true );
				};
				// a label under the dial's middle, in glowing strokes (DialLabel)
				auto label = [&]( const float (*strokes)[4], int count )
				{
					for (int i = 0; i < count; i++)
					{
						V from = at + normal * 0.66f + right * strokes[i][0] + up * strokes[i][1];
						V to = at + normal * 0.66f + right * strokes[i][2] + up * strokes[i][3];
						b.Tube( { from, to }, 0.035f, 6, MakeMaterial( 0xc8d8dc, 0.0f, 0.4f, PATTERN_GLOW ), true, true );
					}
				};
				if (which == NEEDLE_SPEED)
					for (int m = -2; m <= 2; m++)
						mark( m * 60.0f, m == 0, m ? 0xc8d8dc : 0x30ff40 );
				else if (which == NEEDLE_REVS)
				{
					for (int m = 0; m <= 9; m++)
						mark( -135.0f + m * 30.0f, false, m >= 8 ? 0xff2a20 : 0xc8d8dc );
					label( REVS_LABEL, sizeof(REVS_LABEL) / sizeof(REVS_LABEL[0]) );
				}
				else
				{
					for (int m = 0; m <= 8; m++)
						mark( -135.0f + m * 30.0f, m == 0 || m == 8, m ? 0xc8d8dc : 0xffb020 );
					std::vector<V> arc;		// the red, from half past three to half past four
					for (int d = 105; d <= 135; d += 5)
						arc.push_back( at + normal * 0.66f + (right * sinf( d * PI / 180.0f ) + up * cosf( d * PI / 180.0f )) * 1.75f );
					b.Tube( arc, 0.09f, 6, MakeMaterial( 0xff2a20, 0.0f, 0.4f, PATTERN_GLOW ), true, true );
					mark( 135.0f, false, 0xff2a20 );
					label( HEIGHT_LABEL, sizeof(HEIGHT_LABEL) / sizeof(HEIGHT_LABEL[0]) );
				}
				ModelBuilder n;
				n.Tube( { up * -0.3f, up * 1.45f }, 0.11f, 8, MakeMaterial( 0xff6a10, 0.0f, 0.4f, PATTERN_GLOW ), true, true );
				c.needle[which].swap( n.vertices );
				c.needleCentre[which] = at + normal * 0.8f;
				c.needleAxis[which] = normal;
				continue;
			}
			b.RoundedBox( at + normal * 0.8f + V( s * 0.4f, 0.6f, 0.0f ), V( 0.16f, 1.1f, 0.08f ), 0.06f, MakeMaterial( 0xff6a10, 0.0f, 0.4f, PATTERN_GLOW ), 1 );
		}
		for (int k = 0; k < 3; k++)
		{
			V at = panel( s * (dw + 2.5f + k * 3.3f), 0.78f );
			b.RoundedBox( at + V( 0.0f, 0.25f, -0.25f ), V( 0.9f, 0.55f, 0.3f ), 0.2f, BLACK, 1 );
			b.Tube( { at + V( 0.0f, 0.4f, -0.4f ), at + V( 0.0f, 1.5f, -1.8f ) }, 0.22f, 8, CHROME, false, true );	// toggle
		}
		// warning lights
		b.Ellipsoid( panel( s * (dw + 2.0f), 0.08f ) + V( 0.0f, 0.2f, -0.2f ), V( 0.6f, 0.6f, 0.35f ),
					 MakeMaterial( s < 0 ? 0x30ff40 : 0xffb020, 0.0f, 0.2f, PATTERN_GLOW ), 10, 6 );
	}

	// The steering wheel, its top just in view: a leather rim, three brushed spokes and a boss
	{
		const V centre( 0.0f, -0.97f * VIEW * 30.0f - 11.0f, 30.0f );
		const V axis = glm::normalize( V( 0.0f, 0.42f, -1.0f ) );
		const V across( 1.0f, 0.0f, 0.0f ), upward = glm::normalize( glm::cross( axis, across ) ) * -1.0f;
		// the wheel itself is built about its hub, to turn with the steering; the column stays
		ModelBuilder s;
		std::vector<V> rim;
		for (int k = 0; k <= 64; k++)
		{
			float a = k * 2 * PI / 64;
			rim.push_back( (across * cosf( a ) + upward * sinf( a )) * 11.0f );
		}
		s.Tube( rim, 1.3f, 14, PAD );
		for (int k = 0; k < 3; k++)
		{
			float a = PI * 0.5f + PI + (k - 1) * PI * 0.62f;
			if (k == 1) a = -PI * 0.5f;
			V dir = across * cosf( a ) + upward * sinf( a );
			s.Tube( { dir * 3.0f, dir * 10.2f }, 0.8f, 10, ALLOY );
		}
		s.Lathe( { glm::vec2( 0.0f, 0.0f ), glm::vec2( 3.4f, 0.0f ), glm::vec2( 3.4f, 1.0f ), glm::vec2( 2.6f, 1.8f ), glm::vec2( 0.0f, 2.0f ) },
				 V( 0.0f ), axis, 24, ALLOY );		// the boss, domed towards the driver
		s.BakeOcclusion( 10.0f );
		c.steering.swap( s.vertices );
		c.steeringCentre = centre;
		c.steeringAxis = axis;		// (axis points from the wheel towards the driver)
		b.Tube( { centre - axis * 1.0f, centre - axis * 30.0f }, 1.4f, 12, STEEL );		// the column, into the dashboard
	}

	// The engine ahead, over the dashboard: the blower and its eight stacks in the middle, four
	// exhausts rising each side, the block mostly out of sight below
	const float ez = 128.0f;
	std::vector<V> flameAt, flameDir;
	const float sight = dash / fz;			// the dashboard's top, as a slope: things below it are hidden
	float eTop = -0.27f * VIEW * ez;		// the stacks' tops, as the classic picture's engine
	b.RoundedBox( V( 0.0f, eTop - 30.0f, ez ), V( 24.0f, 12.0f, 34.0f ), 4.0f, BLOCK );
	b.RoundedBox( V( 0.0f, eTop - 14.0f, ez - 2.0f ), V( 15.0f, 6.0f, 24.0f ), 2.5f, ALLOY );		// blower
	for (int i = 0; i < 7; i++)
		b.RoundedBox( V( 0.0f, eTop - 14.0f, ez - 20.0f + i * 6.6f ), V( 15.6f, 6.5f, 0.6f ), 0.5f, ALLOY, 1 );
	b.RoundedBox( V( 0.0f, eTop - 7.3f, ez - 2.0f ), V( 16.0f, 1.8f, 17.0f ), 1.0f, ALLOY );			// injector plate
	for (int row = 0; row < 4; row++)
		for (int s = -1; s <= 1; s += 2)
		{
			V at( s * 7.5f, eTop - 5.7f, ez - 12.0f + row * 8.0f );
			b.Lathe( { glm::vec2( 2.6f, 0.0f ), glm::vec2( 2.5f, 1.2f ), glm::vec2( 2.9f, 2.6f ), glm::vec2( 3.7f, 3.6f ), glm::vec2( 3.4f, 4.1f ),
					   glm::vec2( 2.2f, 3.4f ) }, at, V( 0, 1, 0 ), 20, CHROME );
		}
	for (int s = -1; s <= 1; s += 2)
	{
		glm::mat4 saved = b.transform;
		b.transform = glm::rotate( glm::translate( saved, V( s * 18.0f, eTop - 17.0f, ez ) ), -s * 0.5f, V( 0, 0, 1 ) );
		b.RoundedBox( V( 0 ), V( 7.0f, 4.0f, 30.0f ), 2.6f, MakeMaterial( superLeague ? 0x202028 : 0x8c1218, 0.3f, 0.55f, PATTERN_CAST ) );
		b.transform = saved;
		for (int i = 0; i < 4; i++)
		{
			float z = ez - 24.0f + i * 12.5f;
			float out = 13.0f + i * 6.5f;
			std::vector<V> pipe = SmoothPath( { V( s * 22.0f, eTop - 28.0f, z ), V( s * 27.0f, eTop - 26.0f, z ), V( s * (out + 4.0f), eTop - 17.0f, z - 2.0f ),
												V( s * (out + 6.0f), eTop - 6.0f, z - 6.0f ), V( s * (out + 6.5f), eTop + 8.0f - i * 1.0f, z - 12.0f ) }, 8 );
			b.Tube( pipe, 2.9f, 18, EXHAUST, false, false, 3.9f );
			V end = pipe.back(), dir = glm::normalize( pipe.back() - pipe[pipe.size() - 2] );
			b.Tube( { end - dir * 3.0f, end - dir * 0.1f }, 2.85f, 18, SOOT, true, false );
			flameAt.push_back( end - dir * 1.0f );
			flameDir.push_back( dir );
		}
	}
	(void)sight;
	BuildFlames( c.flame, flameAt, flameDir, 2.9f, 22.0f );

	// The front wheels' places: at the opening's lower corners, outside the engine
	c.wheelRadius = 13.0f;
	c.wheelCentre[0] = V( -47.0f, -0.25f * VIEW * 112.0f - c.wheelRadius, 112.0f );
	c.wheelCentre[1] = V( 47.0f, c.wheelCentre[0].y, 112.0f );
	// the arms' pivots on the chassis, beside the engine
	c.armPivot[0] = V( -22.0f, c.wheelCentre[0].y - 2.0f, 112.0f );
	c.armPivot[1] = V( 22.0f, c.wheelCentre[0].y - 2.0f, 112.0f );
	c.hubInset = 8.0f;
	// brake calipers and uprights move with the wheels: in the arms' mesh, at their outer ends

	// Light blocked by the wheels too (where they are at rest), then they're taken out again
	size_t own = b.vertices.size();
	for (int w = 0; w < 2; w++)
		b.Lathe( { glm::vec2( 0.0f, -6.0f ), glm::vec2( c.wheelRadius, -6.0f ), glm::vec2( c.wheelRadius, 6.0f ), glm::vec2( 0.0f, 6.0f ) },
				 c.wheelCentre[w], V( 1, 0, 0 ), 24, BLACK );
	b.BakeOcclusion( 30.0f );
	b.vertices.resize( own );
	c.body.swap( b.vertices );

	// The suspension, right-hand side, with its pivot at the origin and the wheel's centre at
	// (wheel - pivot): two wishbones, the upright, and a coil-over
	{
		ModelBuilder a;
		V hub = c.wheelCentre[1] - c.armPivot[1] - V( c.hubInset, 0.0f, 0.0f );
		a.Tube( { V( 0.0f, -3.0f, -9.0f ), hub + V( 0.0f, -4.5f, 0.0f ), V( 0.0f, -3.0f, 9.0f ) }, 1.0f, 10, STEEL );
		a.Tube( { V( 0.0f, 5.0f, -7.0f ), hub + V( 0.0f, 5.5f, 0.0f ), V( 0.0f, 5.0f, 7.0f ) }, 0.9f, 10, STEEL );
		a.RoundedBox( hub + V( 0.5f, 0.5f, 0.0f ), V( 1.5f, 6.5f, 2.2f ), 0.9f, BLOCK );
		a.Tube( { hub, hub + V( 4.0f, 0.0f, 0.0f ) }, 1.6f, 12, STEEL, false, true );
		a.RoundedBox( hub + V( 3.0f, 5.0f, -3.5f ), V( 1.6f, 2.2f, 3.2f ), 0.8f, MakeMaterial( 0xd8a020, 0.4f, 0.4f, PATTERN_PAINT ) );
		a.BakeOcclusion( 10.0f );
		c.arms.swap( a.vertices );
	}

	ModelBuilder w;
	BuildWheel( w, c.wheelRadius, 12.0f, true );
	w.BakeOcclusion( 10.0f );
	c.wheel.swap( w.vertices );
}

void BuildDamageLights( std::vector<ModelVertex> &out )
{
	// Wrapped round the front of the frame's bottom bar (as BuildCockpitModel places it: along the
	// dashboard's top), so it hides nothing of the view: a dark band a little proud of the bar,
	// with the lights following its curve
	const float dz = 62.0f - 4.0f, dTop = DASH * VIEW * dz;
	const V bar( 0.0f, dTop + 0.6f, dz + 1.2f );
	const float radius = 2.4f * 0.9f + 0.12f;		// the bar's, and a little more
	const float halfWidth = 12.6f, halfAngle = 0.75f;	// across, and round the bar (radians from the front)
	// a point on the band: x across, a from the front round towards the top
	auto onBand = [&]( float x, float a, float lift ) { return bar + V( x, (radius + lift) * sinf( a ), -(radius + lift) * cosf( a ) ); };

	ModelBuilder b;
	const Material HOUSING = MakeMaterial( 0x121214, 0.0f, 0.5f, PATTERN_RUBBER );
	b.Surface( 24, 8, [&]( float u, float v ) { return onBand( (u * 2.0f - 1.0f) * halfWidth, (1.0f - v * 2.0f) * halfAngle, 0.0f ); },
			   HOUSING, false );
	// a rim round its edges, so it looks set in rather than painted on
	std::vector<V> rim;
	for (int k = 0; k <= 8; k++)
		rim.push_back( onBand( -halfWidth, halfAngle - 2.0f * halfAngle * k / 8, 0.0f ) );
	for (int k = 0; k <= 8; k++)
		rim.push_back( onBand( halfWidth, -halfAngle + 2.0f * halfAngle * k / 8, 0.0f ) );
	rim.push_back( rim.front() );
	b.Tube( rim, 0.18f, 6, HOUSING );

	// the lights: domes on the band, the crack's row above the middle, the holes' row below it
	const float crackRow = 0.27f, holeRow = -0.33f;
	for (int i = 0; i < DAMAGE_LIGHTS; i++)
	{
		float x = -11.0f + 22.0f * i / (DAMAGE_LIGHTS - 1);
		Material led = MakeMaterial( 0x202020, 0.0f, 0.1f, PATTERN_LED, static_cast<float>(i) / (DAMAGE_LIGHTS - 1) );
		b.Ellipsoid( onBand( x, crackRow, 0.0f ), V( 0.58f, 0.58f, 0.58f ) * 0.95f, led, 10, 6 );
	}
	for (int j = 0; j < HOLE_LIGHTS; j++)
	{
		float x = 7.2f - 14.4f * j / (HOLE_LIGHTS - 1);		// from the right, as the holes
		Material led = MakeMaterial( 0x202020, 0.0f, 0.1f, PATTERN_LED, 2.0f + j );
		b.Ellipsoid( onBand( x, holeRow, 0.0f ), V( 0.36f ), led, 8, 5 );
	}
	out = b.vertices;
}
