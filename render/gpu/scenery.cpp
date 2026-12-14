/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// The countryside round a track (see scenery.h). World units are about a centimetre: a track
// cube is 4096 across, and the track area 16 cubes (about 650 metres).
//
// A few trees of each kind are built and shaded once, then copied all over the place, each turned,
// sized and tinted its own way.

#include "render/gpu/scenery.h"

#include <math.h>
#include <algorithm>
#include <glm/gtc/matrix_transform.hpp>

namespace
{

const float PI_F = 3.14159265f;
const float CELL = 1024.0f;					// the keep-clear map's squares
const float REACH = 300000.0f;				// how far out it covers, each way from the track's middle
const float CLEAR_OF_TREES = 6500.0f;		// nothing this close to the track (cars do leave it)
const float CLEAR_OF_BUILDINGS = 16000.0f;	// and no buildings this close
const float FURTHEST = 190000.0f;			// from the track's middle: the haze hides anything beyond

// A small random number generator, so the same seed always gives the same countryside
struct Random
{
	unsigned state;
	explicit Random( unsigned seed ) : state( seed * 2654435761u + 12345u ) { Next(); Next(); }
	unsigned Next( void )
	{
		state ^= state << 13;
		state ^= state >> 17;
		state ^= state << 5;
		return state;
	}
	float Unit( void ) { return (Next() & 0xffffff) / 16777216.0f; }		// 0 to 1
	float Range( float lo, float hi ) { return lo + (hi - lo) * Unit(); }
};

// How near the track each square of the ground is: 0 clear, 1 too near for buildings, 2 too near for anything
class ClearMap
{
public:
	ClearMap( const std::vector<glm::vec2> &track, glm::vec2 centre ) : centre( centre )
	{
		size = static_cast<int>(2.0f * REACH / CELL);
		level.assign( static_cast<size_t>(size) * size, 0 );
		for (size_t i = 0; i < track.size(); i++)
			Mark( track[i] );
	}

	int At( glm::vec2 p ) const
	{
		int x = static_cast<int>(floorf( (p.x - centre.x + REACH) / CELL ));
		int z = static_cast<int>(floorf( (p.y - centre.y + REACH) / CELL ));
		if (x < 0 || z < 0 || x >= size || z >= size)
			return 0;
		return level[static_cast<size_t>(z) * size + x];
	}

private:
	glm::vec2 centre;
	int size;
	std::vector<unsigned char> level;

	void Mark( glm::vec2 p )
	{
		int cx = static_cast<int>(floorf( (p.x - centre.x + REACH) / CELL ));
		int cz = static_cast<int>(floorf( (p.y - centre.y + REACH) / CELL ));
		int r = static_cast<int>(ceilf( CLEAR_OF_BUILDINGS / CELL )) + 1;
		for (int z = cz - r; z <= cz + r; z++)
			for (int x = cx - r; x <= cx + r; x++)
			{
				if (x < 0 || z < 0 || x >= size || z >= size)
					continue;
				glm::vec2 middle( centre.x - REACH + (x + 0.5f) * CELL, centre.y - REACH + (z + 0.5f) * CELL );
				float d = glm::length( middle - p ) - CELL * 0.71f;		// to the square's nearest part
				unsigned char &l = level[static_cast<size_t>(z) * size + x];
				if (d < CLEAR_OF_TREES)
					l = 2;
				else if (d < CLEAR_OF_BUILDINGS && l < 1)
					l = 1;
			}
	}
};

// One tree, built about its foot, ready to be copied
struct Prototype
{
	std::vector<ModelVertex> vertices;
};

// A conifer: a trunk and tiers of drooping foliage, narrowing to the top. Height 1, roughly.
Prototype Conifer( Random &random )
{
	ModelBuilder b;
	const Material bark = MakeMaterial( 0x4a3a2c, 0.0f, 0.9f, PATTERN_PLAIN );
	const Material needles = MakeMaterial( 0x2c4a2c, 0.0f, 0.85f, PATTERN_FOLIAGE );
	const float height = 2000.0f, radius = random.Range( 380.0f, 520.0f );
	b.Tube( { glm::vec3( 0.0f, -40.0f, 0.0f ), glm::vec3( 0.0f, height * 0.5f, 0.0f ) }, 45.0f, 6, bark, false, false, 25.0f );
	const int tiers = 4;
	for (int t = 0; t < tiers; t++)
	{
		float f = static_cast<float>(t) / tiers;
		float y0 = height * (0.12f + 0.2f * f);
		float r = radius * (1.0f - 0.62f * f) * random.Range( 0.9f, 1.08f );
		float h = height * (0.42f - 0.07f * f);
		// from just above the axis underneath, out and down to the drooping edge, then up to the tip
		std::vector<glm::vec2> profile = { glm::vec2( 0.0f, h * 0.25f ), glm::vec2( r * 0.75f, h * 0.02f ), glm::vec2( r, 0.0f ),
										   glm::vec2( r * 0.82f, h * 0.18f ), glm::vec2( r * 0.4f, h * 0.62f ), glm::vec2( 0.0f, h ) };
		b.Lathe( profile, glm::vec3( 0.0f, y0, 0.0f ), glm::vec3( 0.0f, 1.0f, 0.0f ), 9, needles );
	}
	b.BakeOcclusion( 260.0f );
	Prototype p;
	p.vertices = b.vertices;
	return p;
}

// A broadleaf tree: a trunk that forks, and a crown of rounded clumps
Prototype Broadleaf( Random &random )
{
	ModelBuilder b;
	const Material bark = MakeMaterial( 0x5a4a3a, 0.0f, 0.9f, PATTERN_PLAIN );
	const Material leaves = MakeMaterial( 0x4c6c30, 0.0f, 0.85f, PATTERN_FOLIAGE );
	const float height = 1200.0f, crown = random.Range( 480.0f, 620.0f );
	glm::vec3 fork( random.Range( -40.0f, 40.0f ), height * 0.38f, random.Range( -40.0f, 40.0f ) );
	b.Tube( { glm::vec3( 0.0f, -40.0f, 0.0f ), fork }, 55.0f, 6, bark, false, false, 42.0f );
	for (int k = 0; k < 3; k++)
	{
		float a = k * 2.0f * PI_F / 3.0f + random.Range( -0.4f, 0.4f );
		glm::vec3 end = fork + glm::vec3( cosf( a ) * crown * 0.45f, height * 0.25f, sinf( a ) * crown * 0.45f );
		b.Tube( { fork, end }, 30.0f, 5, bark, false, false, 14.0f );
	}
	// the crown: a big clump in the middle and smaller ones round it
	b.Ellipsoid( glm::vec3( 0.0f, height * 0.7f, 0.0f ), glm::vec3( crown * 0.85f, crown * 0.62f, crown * 0.85f ), leaves, 10, 7 );
	int clumps = 4 + static_cast<int>(random.Unit() * 3.0f);
	for (int k = 0; k < clumps; k++)
	{
		float a = k * 2.0f * PI_F / clumps + random.Range( -0.3f, 0.3f );
		float r = crown * random.Range( 0.45f, 0.62f );
		glm::vec3 at( cosf( a ) * crown * 0.55f, height * random.Range( 0.55f, 0.8f ), sinf( a ) * crown * 0.55f );
		b.Ellipsoid( at, glm::vec3( r, r * 0.8f, r ), leaves, 8, 6 );
	}
	b.BakeOcclusion( 320.0f );
	Prototype p;
	p.vertices = b.vertices;
	return p;
}

// A copy of a prototype: turned, sized (wider or taller), tinted, standing at foot
void Place( const Prototype &p, std::vector<ModelVertex> &out, glm::vec3 foot, float turn, float size, float tall,
			glm::vec3 tint, float extra )
{
	float c = cosf( turn ), s = sinf( turn );
	glm::vec3 scale( size, size * tall, size );
	for (size_t i = 0; i < p.vertices.size(); i++)
	{
		ModelVertex v = p.vertices[i];
		glm::vec3 at( v.x * scale.x, v.y * scale.y, v.z * scale.z );
		v.x = foot.x + c * at.x + s * at.z;
		v.y = foot.y + at.y;
		v.z = foot.z - s * at.x + c * at.z;
		glm::vec3 n = glm::normalize( glm::vec3( v.nx / scale.x, v.ny / scale.y, v.nz / scale.z ) );
		v.nx = c * n.x + s * n.z;
		v.ny = n.y;
		v.nz = -s * n.x + c * n.z;
		if (v.pattern == PATTERN_FOLIAGE)
		{
			v.r *= tint.x;
			v.g *= tint.y;
			v.b *= tint.z;
			v.extra = extra;
		}
		out.push_back( v );
	}
}

// A leaf colour for one tree: summer greens, some yellower in the heat, a few darker
glm::vec3 LeafTint( Random &random )
{
	float k = random.Unit();
	if (k < 0.15f)
		return glm::vec3( 1.25f, 1.12f, 0.8f );		// yellowing
	if (k < 0.3f)
		return glm::vec3( 0.8f, 0.85f, 0.9f );		// dark
	float j = random.Range( 0.9f, 1.1f );
	return glm::vec3( j * random.Range( 0.92f, 1.08f ), j, j * random.Range( 0.9f, 1.05f ) );
}

// A pitched roof from eave to eave along x, over a building half wide (z) and half long (x)
void Roof( ModelBuilder &b, glm::vec3 eaves, float halfLong, float halfWide, float rise, float overhang, const Material &m )
{
	glm::vec3 a( -halfLong - overhang, eaves.y, -halfWide - overhang ), d( -halfLong - overhang, eaves.y, halfWide + overhang );
	glm::vec3 ridge0( -halfLong - overhang, eaves.y + rise, 0.0f ), ridge1( halfLong + overhang, eaves.y + rise, 0.0f );
	glm::vec3 a1( halfLong + overhang, eaves.y, -halfWide - overhang ), d1( halfLong + overhang, eaves.y, halfWide + overhang );
	glm::vec3 o( eaves.x, 0.0f, eaves.z );
	b.Polygon( { a + o, a1 + o, ridge1 + o, ridge0 + o }, m );
	b.Polygon( { d + o, ridge0 + o, ridge1 + o, d1 + o }, m );
	// and their undersides, so the roof isn't see-through from below
	b.Polygon( { a + o, ridge0 + o, ridge1 + o, a1 + o }, m );
	b.Polygon( { d + o, d1 + o, ridge1 + o, ridge0 + o }, m );
}

// The gable ends: triangles of wall under the roof
void Gables( ModelBuilder &b, glm::vec3 centre, float halfLong, float halfWide, float eaves, float rise, const Material &m )
{
	for (int s = -1; s <= 1; s += 2)
	{
		float x = centre.x + s * halfLong;
		glm::vec3 l( x, eaves, centre.z - halfWide ), r( x, eaves, centre.z + halfWide ), top( x, eaves + rise, centre.z );
		if (s > 0)
			b.Polygon( { l, top, r }, m );
		else
			b.Polygon( { l, r, top }, m );
	}
}

// A farm: a house, a barn, perhaps a silo, about the middle of the yard, turned to face along x
void Farm( Random &random, std::vector<ModelVertex> &out, glm::vec2 at, float turn )
{
	ModelBuilder b;
	b.transform = glm::rotate( glm::translate( glm::mat4( 1.0f ), glm::vec3( at.x, 0.0f, at.y ) ), turn, glm::vec3( 0.0f, 1.0f, 0.0f ) );
	const Material render = MakeMaterial( random.Unit() < 0.5f ? 0xe8e0cc : 0xd8cbb0, 0.0f, 0.9f );
	const Material slate = MakeMaterial( 0x4a4e56, 0.0f, 0.6f );
	const Material tiles = MakeMaterial( 0x8a4632, 0.0f, 0.75f );
	const Material barnWall = MakeMaterial( random.Unit() < 0.6f ? 0x8c2e24 : 0x6c7064, 0.0f, 0.8f );
	const Material tin = MakeMaterial( 0x8a8e90, 0.7f, 0.45f, PATTERN_BRUSHED );
	const Material window = MakeMaterial( 0x22282e, 0.0f, 0.15f );
	const Material door = MakeMaterial( 0x3a2a20, 0.0f, 0.7f );

	// The house
	glm::vec3 house( 0.0f, 0.0f, 0.0f );
	float hl = 550.0f, hw = 400.0f, he = 560.0f, hr = 330.0f;
	b.RoundedBox( house + glm::vec3( 0.0f, he * 0.5f, 0.0f ), glm::vec3( hl, he * 0.5f, hw ), 8.0f, render, 1 );
	Gables( b, house, hl, hw, he, hr, render );
	Roof( b, house + glm::vec3( 0.0f, he, 0.0f ), hl, hw, hr, 40.0f, random.Unit() < 0.5f ? slate : tiles );
	b.RoundedBox( house + glm::vec3( hl * 0.55f, he + hr * 0.75f, hw * 0.25f ), glm::vec3( 45.0f, 140.0f, 45.0f ), 4.0f, render, 1 );		// chimney
	for (int f = 0; f < 2; f++)
		for (int k = -1; k <= 1; k += 2)
			b.RoundedBox( house + glm::vec3( k * hl * 0.5f, 150.0f + f * 230.0f, -hw - 2.0f ), glm::vec3( 70.0f, 60.0f, 3.0f ), 2.0f, window, 1 );
	b.RoundedBox( house + glm::vec3( 0.0f, 110.0f, -hw - 2.0f ), glm::vec3( 50.0f, 110.0f, 3.0f ), 2.0f, door, 1 );

	// The barn, across the yard
	glm::vec3 barn( random.Range( -300.0f, 300.0f ), 0.0f, random.Range( 1500.0f, 2000.0f ) );
	float bl = random.Range( 1000.0f, 1400.0f ), bw = 650.0f, be = 600.0f, br = 420.0f;
	b.RoundedBox( barn + glm::vec3( 0.0f, be * 0.5f, 0.0f ), glm::vec3( bl, be * 0.5f, bw ), 6.0f, barnWall, 1 );
	Gables( b, barn, bl, bw, be, br, barnWall );
	Roof( b, barn + glm::vec3( 0.0f, be, 0.0f ), bl, bw, br, 30.0f, tin );
	b.RoundedBox( barn + glm::vec3( 0.0f, 230.0f, -bw - 2.0f ), glm::vec3( 260.0f, 230.0f, 3.0f ), 2.0f, door, 1 );

	// A silo beside it, sometimes
	if (random.Unit() < 0.6f)
	{
		glm::vec3 silo = barn + glm::vec3( bl + 450.0f, 0.0f, random.Range( -200.0f, 200.0f ) );
		float r = 280.0f, h = random.Range( 1300.0f, 1700.0f );
		b.Lathe( { glm::vec2( 0.0f, 0.0f ), glm::vec2( r, 0.0f ), glm::vec2( r, h ), glm::vec2( r * 0.7f, h + r * 0.55f ), glm::vec2( 0.0f, h + r * 0.75f ) },
				 silo, glm::vec3( 0.0f, 1.0f, 0.0f ), 14, tin, 6.0f );
	}
	b.BakeOcclusion( 600.0f );
	out.insert( out.end(), b.vertices.begin(), b.vertices.end() );
}

// The triangles sorted into squares this size across, each with the box round it
const float TILE = 16384.0f;

void SortIntoTiles( std::vector<ModelVertex> &vertices, std::vector<SceneryTile> &tiles )
{
	struct Triangle { long long key; size_t at; };
	std::vector<Triangle> order;
	for (size_t t = 0; t + 2 < vertices.size(); t += 3)
	{
		float x = (vertices[t].x + vertices[t + 1].x + vertices[t + 2].x) / 3.0f;
		float z = (vertices[t].z + vertices[t + 1].z + vertices[t + 2].z) / 3.0f;
		long long tx = static_cast<long long>(floorf( x / TILE )) + 1000, tz = static_cast<long long>(floorf( z / TILE )) + 1000;
		Triangle k = { tz * 4000 + tx, t };
		order.push_back( k );
	}
	std::stable_sort( order.begin(), order.end(), []( const Triangle &a, const Triangle &b ) { return a.key < b.key; } );
	std::vector<ModelVertex> sorted;
	sorted.reserve( vertices.size() );
	tiles.clear();
	for (size_t i = 0; i < order.size(); i++)
	{
		if (i == 0 || order[i].key != order[i - 1].key)
		{
			SceneryTile tile = { static_cast<unsigned>(sorted.size()), 0, glm::vec3( 1e30f ), glm::vec3( -1e30f ) };
			tiles.push_back( tile );
		}
		SceneryTile &tile = tiles.back();
		for (int k = 0; k < 3; k++)
		{
			const ModelVertex &v = vertices[order[i].at + k];
			sorted.push_back( v );
			tile.lo = glm::min( tile.lo, glm::vec3( v.x, v.y, v.z ) );
			tile.hi = glm::max( tile.hi, glm::vec3( v.x, v.y, v.z ) );
		}
		tile.count += 3;
	}
	vertices.swap( sorted );
}

}

void BuildScenery( const std::vector<glm::vec2> &track, unsigned seed, std::vector<ModelVertex> &out,
				   std::vector<SceneryTile> &tiles )
{
	out.clear();
	tiles.clear();
	if (track.empty())
		return;
	glm::vec2 lo( 1e30f ), hi( -1e30f );
	for (size_t i = 0; i < track.size(); i++)
	{
		lo = glm::min( lo, track[i] );
		hi = glm::max( hi, track[i] );
	}
	glm::vec2 centre = (lo + hi) * 0.5f;
	ClearMap clear( track, centre );
	Random random( seed + 1 );

	std::vector<Prototype> conifers, broadleaves;
	for (int k = 0; k < 4; k++)
	{
		conifers.push_back( Conifer( random ) );
		broadleaves.push_back( Broadleaf( random ) );
	}

	// Somewhere at random, more of them nearer the track than far out
	auto Somewhere = [&]( float nearest )
	{
		float a = random.Range( 0.0f, 2.0f * PI_F );
		float r = nearest + (FURTHEST - nearest) * powf( random.Unit(), 0.8f );
		return centre + glm::vec2( cosf( a ), sinf( a ) ) * r;
	};
	auto Tree = [&]( glm::vec2 p, float coniferShare )
	{
		if (clear.At( p ) >= 2)
			return;
		bool conifer = random.Unit() < coniferShare;
		const Prototype &proto = conifer ? conifers[random.Next() % conifers.size()] : broadleaves[random.Next() % broadleaves.size()];
		float size = random.Range( 0.75f, 1.3f ) * (conifer ? 1.0f : 1.1f);
		Place( proto, out, glm::vec3( p.x, 0.0f, p.y ), random.Range( 0.0f, 2.0f * PI_F ), size, random.Range( 0.88f, 1.15f ),
			   LeafTint( random ), random.Unit() );
	};

	// Woods: clumps of trees, some mostly conifers (plantations), some mixed
	for (int w = 0; w < 55; w++)
	{
		glm::vec2 middle = Somewhere( 9000.0f );
		float radius = random.Range( 2500.0f, 11000.0f );
		float coniferShare = random.Unit() < 0.35f ? 0.9f : 0.25f;
		int trees = static_cast<int>(radius * radius / 2.2e6f) + 5;
		for (int t = 0; t < trees; t++)
		{
			float a = random.Range( 0.0f, 2.0f * PI_F ), r = radius * sqrtf( random.Unit() );
			Tree( middle + glm::vec2( cosf( a ), sinf( a ) ) * r, coniferShare );
		}
	}

	// Hedgerows between the fields, with a tree now and then
	const Material hedge = MakeMaterial( 0x3e5c2c, 0.0f, 0.85f, PATTERN_FOLIAGE );
	ModelBuilder hedges;
	for (int h = 0; h < 32; h++)
	{
		glm::vec2 start = Somewhere( 9000.0f );
		float a = random.Range( 0.0f, PI_F );
		glm::vec2 along( cosf( a ), sinf( a ) );
		float length = random.Range( 9000.0f, 30000.0f );
		for (float d = 0.0f; d < length; d += 460.0f)
		{
			glm::vec2 p = start + along * d + glm::vec2( -along.y, along.x ) * random.Range( -60.0f, 60.0f );
			if (clear.At( p ) >= 2)
				continue;
			float r = random.Range( 250.0f, 330.0f );
			hedges.Ellipsoid( glm::vec3( p.x, random.Range( 90.0f, 140.0f ), p.y ), glm::vec3( r, random.Range( 150.0f, 210.0f ), r * 0.7f ), hedge, 7, 4 );
			if (random.Unit() < 0.08f)
				Tree( p, 0.1f );
		}
	}
	out.insert( out.end(), hedges.vertices.begin(), hedges.vertices.end() );

	// Lone trees in the fields
	for (int t = 0; t < 140; t++)
		Tree( Somewhere( 8000.0f ), 0.2f );

	// Farms, well away from the track, with trees round them
	for (int f = 0, tries = 0; f < 6 && tries < 200; tries++)
	{
		glm::vec2 p = Somewhere( 30000.0f );
		bool clearAround = true;
		for (int k = 0; k < 9 && clearAround; k++)
			clearAround = clear.At( p + glm::vec2( (k % 3 - 1) * 2500.0f, (k / 3 - 1) * 2500.0f ) ) == 0;
		if (!clearAround)
			continue;
		Farm( random, out, p, random.Range( 0.0f, 2.0f * PI_F ) );
		for (int t = 0; t < 6; t++)
			Tree( p + glm::vec2( random.Range( -2600.0f, 2600.0f ), random.Range( -3200.0f, -1300.0f ) ), 0.3f );
		f++;
	}
	SortIntoTiles( out, tiles );
}
