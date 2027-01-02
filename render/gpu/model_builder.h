/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// Building detailed models in code, for the hi-res renderer's cars and cockpit: shapes swept,
// turned and lofted from curves, with smooth normals, texture coordinates and a material per
// vertex (shaders/model.frag), and light blocked by the model itself (ambient occlusion) worked
// out once when the model is built.

#ifndef _RENDER_MODEL_BUILDER_H_
#define _RENDER_MODEL_BUILDER_H_

#include <functional>
#include <vector>
#include <glm/glm.hpp>

// The surface patterns shaders/model.frag knows (Material::pattern)
enum ModelPattern
{
	PATTERN_PLAIN = 0,		// just the colour, metalness and roughness
	PATTERN_PAINT,			// metallic paint under a clear coat
	PATTERN_CHROME,			// polished metal
	PATTERN_BRUSHED,		// brushed metal: fine streaks along u
	PATTERN_CAST,			// cast metal: speckled and dull
	PATTERN_TYRE,			// rubber: tread across the middle of v, sidewalls at its ends; u goes round
	PATTERN_CARBON,			// carbon fibre weave, in u and v
	PATTERN_PADDING,		// padded vinyl
	PATTERN_DISPLAY,		// the dashboard's display (the instruments texture), in u and v
	PATTERN_EXHAUST,		// chrome turning gold and blue with heat towards v = 0
	PATTERN_FRAME,			// paint, with the damage (crack and holes) along u
	PATTERN_RUBBER,			// dull rubber and plastic: hoses, grips
	PATTERN_GLOW,			// lights: the colour as it is, not lit
	PATTERN_VISOR,			// a tinted visor: dark glossy glass
	PATTERN_FOLIAGE,		// leaves and needles: clumps of light and shade (extra: varies it from tree to tree)
	PATTERN_LED,			// a damage light (extra: 0 to 1 along the crack's row, 2 and up the holes' row)
};

struct ModelVertex
{
	float x, y, z;
	float nx, ny, nz;
	float r, g, b;
	float metal, rough, pattern;
	float ao;				// 1 open, 0 blocked
	float u, v;
	float extra;			// for the pattern (e.g. how worn)
};

struct Material
{
	glm::vec3 colour;
	float metal, rough;
	int pattern;
	float extra;
};
Material MakeMaterial( unsigned rgb, float metal, float rough, int pattern = PATTERN_PLAIN, float extra = 0.0f );

class ModelBuilder
{
public:
	std::vector<ModelVertex> vertices;
	glm::mat4 transform;		// applied to everything added

	ModelBuilder();

	// A surface from a grid of points: f(u, v) for u and v from 0 to 1, nu by nv quads. Normals come
	// from the grid, so it is smooth. wrapU: u = 1 meets u = 0 (a closed ring). The texture
	// coordinates are u * uScale and v * vScale.
	void Surface( int nu, int nv, const std::function<glm::vec3( float, float )> &f, const Material &m,
				  bool wrapU, float uScale = 1.0f, float vScale = 1.0f );

	// A tube along a path, round in cross-section (radius at the start, radiusEnd at the end; less
	// than 0 for the same), with flat ends if wanted. u goes round, v along (in units of length / 10).
	void Tube( const std::vector<glm::vec3> &path, float radius, int sides, const Material &m,
			   bool capStart = false, bool capEnd = false, float radiusEnd = -1.0f );
	// The same along a smooth curve through the points (Catmull-Rom), steps per span
	void CurvedTube( const std::vector<glm::vec3> &points, int steps, float radius, int sides, const Material &m,
					 bool capStart = false, bool capEnd = false, float radiusEnd = -1.0f );

	// A shape turned round an axis: the profile is (distance from the axis, distance along it),
	// from one end to the other. u goes round, v along the profile (0 to 1).
	void Lathe( const std::vector<glm::vec2> &profile, const glm::vec3 &origin, const glm::vec3 &axis, int sides,
				const Material &m, float uScale = 1.0f );

	// A box with rounded edges and corners
	void RoundedBox( const glm::vec3 &centre, const glm::vec3 &half, float radius, const Material &m, int steps = 3 );

	void Ellipsoid( const glm::vec3 &centre, const glm::vec3 &radii, const Material &m, int nu = 24, int nv = 14 );

	// A shell through closed cross-sections (each the same number of points, in order round),
	// smoothed between them. u goes round, v along.
	void Loft( const std::vector<std::vector<glm::vec3> > &sections, int steps, const Material &m );
	// The same over part of each ring only: count points from first (wrapping round), not closed
	void LoftPart( const std::vector<std::vector<glm::vec3> > &sections, int steps, const Material &m, int first, int count );

	// A flat polygon (convex, in order), one sided as far as the normal goes (the shader lights both)
	void Polygon( const std::vector<glm::vec3> &points, const Material &m );

	// Light blocked by the model itself, for every vertex: rays out into the model's own shapes.
	// reach: how far (model units) something still darkens a point.
	void BakeOcclusion( float reach );
};

// Flames (shaders/flame.frag) coming out of pipes: at each point, along each direction; radius
// at the pipe, length. Each flame's number is in the vertices' extra, so they flicker apart.
void BuildFlames( std::vector<ModelVertex> &out, const std::vector<glm::vec3> &at, const std::vector<glm::vec3> &direction,
				  float radius, float length );

// Points on a smooth curve through points (Catmull-Rom), steps per span, ends included
std::vector<glm::vec3> SmoothPath( const std::vector<glm::vec3> &points, int steps );

// A rounded rectangle, as a closed ring of points in the plane z (x, y half sizes; corner radius)
std::vector<glm::vec3> RoundedRect( float halfX, float halfY, float radius, float z, int cornerSteps, float centreY = 0.0f );

#endif
