/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

#include "render/gpu/particles.h"

#include <algorithm>
#include <math.h>

namespace {

// The drawing's units are about a centimetre (the car is 162 wide and its wheels 256 apart)
const float GRAVITY = 1500.0f;				// on the sparks: a little more than real, so they arc quickly
const float SPARK_WIDTH = 2.4f;
const float SPARK_STREAK = 0.035f;			// seconds of movement a streak shows
const float SPARK_STREAK_MAX = 70.0f;
const float DUST_DRAG = 1.5f;				// how quickly a cloud stops moving (per second)
const float DUST_RISE = 60.0f;
const float CUT_DISTANCE = 2000.0f;			// the car moved further than this in one picture: put somewhere new
const glm::vec3 DUST_COLOUR( 0.80f, 0.72f, 0.56f );	// dry earth, from the grass

void Add( ParticleVertex *&out, const glm::vec3 &p, float u, float v, float which, const glm::vec4 &colour )
{
	ParticleVertex vertex = { p.x, p.y, p.z, u, v, which, colour.r, colour.g, colour.b, colour.a };
	*out++ = vertex;
}

// Two triangles: a b c, a c d
void AddQuad( ParticleVertex *&out, const glm::vec3 p[4], const float uv[4][2], float which, const glm::vec4 &colour )
{
	const int order[6] = { 0, 1, 2, 0, 2, 3 };
	for (int k = 0; k < 6; k++)
		Add( out, p[order[k]], uv[order[k]][0], uv[order[k]][1], which, colour );
}

}

Particles::Particles() : sparkCount( 0 ), dustCount( 0 ), sparksDue( 0.0f ), carVelocity( 0.0f ), lastCar( 0.0f ),
	carKnown( false ), seed( 0x9e3779b9u )
{
	for (int i = 0; i < 4; i++)
		dustDue[i] = 0.0f;
}

void Particles::Clear( void )
{
	sparkCount = dustCount = 0;
	sparksDue = 0.0f;
	for (int i = 0; i < 4; i++)
		dustDue[i] = 0.0f;
	carKnown = false;
	carVelocity = glm::vec3( 0.0f );
}

// Their own random numbers (xorshift): never rand(), which the opponent shares
float Particles::Random( float from, float to )
{
	seed ^= seed << 13;
	seed ^= seed >> 17;
	seed ^= seed << 5;
	return from + (to - from) * static_cast<float>( seed & 0xffffff ) / 16777216.0f;
}

void Particles::Update( float seconds, int kind, long ferocity, int side, const glm::mat4 &car, const glm::vec3 wheels[4], float ground )
{
	if (seconds <= 0.0f)
		return;
	if (seconds > 0.1f)
		seconds = 0.1f;

	// How fast the car is going, smoothed over a few pictures
	glm::vec3 at = glm::vec3( car[3] );
	if (carKnown && glm::length( at - lastCar ) > CUT_DISTANCE)
		Clear();
	if (carKnown)
		carVelocity += ((at - lastCar) / seconds - carVelocity) * std::min( 1.0f, seconds * 12.0f );
	lastCar = at;
	carKnown = true;

	// Move those there are, and drop those that have gone
	int kept = 0;
	for (int i = 0; i < sparkCount; i++)
	{
		Spark s = sparks[i];
		s.age += seconds;
		if (s.age >= s.life)
			continue;
		s.velocity.y -= GRAVITY * seconds;
		s.velocity *= expf( -1.2f * seconds );
		s.position += s.velocity * seconds;
		sparks[kept++] = s;
	}
	sparkCount = kept;
	kept = 0;
	for (int i = 0; i < dustCount; i++)
	{
		Cloud c = dust[i];
		c.age += seconds;
		if (c.age >= c.life)
			continue;
		c.velocity *= expf( -DUST_DRAG * seconds );
		c.velocity.y += DUST_RISE * seconds;
		c.position += c.velocity * seconds;
		dust[kept++] = c;
	}
	dustCount = kept;

	const glm::mat3 turn( car );
	const float fierce = static_cast<float>( ferocity );
	if (kind == 1)
	{
		// From along the side going over the edge, or (dragging wrecked) from under the car
		sparksDue += seconds * (40.0f + 8.0f * fierce);
		const float strength = 0.45f + 0.8f * std::min( fierce, 50.0f ) / 50.0f;
		while (sparksDue >= 1.0f && sparkCount < MAX_SPARKS)
		{
			sparksDue -= 1.0f;
			glm::vec3 from, push;
			if (side)
			{
				from = glm::vec3( side * Random( 50.0f, 66.0f ), ground + Random( 0.0f, 6.0f ), Random( -60.0f, 190.0f ) );
				push = glm::vec3( side * Random( 80.0f, 380.0f ), Random( 500.0f, 1100.0f ) * strength, -Random( 0.0f, 200.0f ) );	// up past the driver at speed, as on the Amiga
			}
			else
			{
				from = glm::vec3( Random( -60.0f, 60.0f ), ground + 4.0f, Random( -60.0f, 190.0f ) );
				push = glm::vec3( Random( -250.0f, 250.0f ), Random( 400.0f, 900.0f ) * strength, -Random( 0.0f, 200.0f ) );
			}
			Spark s;
			s.position = glm::vec3( car * glm::vec4( from, 1.0f ) );
			s.velocity = carVelocity * Random( 0.75f, 0.95f ) + turn * push;	// scraped off a car going at that speed
			s.age = 0.0f;
			s.life = Random( 0.22f, 0.6f );
			sparks[sparkCount++] = s;
		}
	}
	else
		sparksDue = 0.0f;

	if (kind == 2)
	{
		// From each wheel, thrown up round the car: big enough to rise into view from the cockpit, as the
		// Amiga's did
		const float scale = 0.5f + 0.5f * std::min( fierce, 16.0f ) / 16.0f;
		for (int w = 0; w < 4; w++)
		{
			const bool rear = w >= 2;
			dustDue[w] += seconds * 1.2f * fierce;		// none when the car is still
			while (dustDue[w] >= 1.0f && dustCount < MAX_DUST)
			{
				dustDue[w] -= 1.0f;
				const float out = wheels[w].x < 0.0f ? -1.0f : 1.0f;
				glm::vec3 from( wheels[w].x + Random( -12.0f, 12.0f ), ground, wheels[w].z + (rear ? -25.0f : Random( 0.0f, 60.0f )) );
				glm::vec3 push( out * Random( 40.0f, 220.0f ), Random( 200.0f, 450.0f ), -Random( 0.0f, 80.0f ) );	// thrown up by the tyres
				Cloud c;
				c.position = glm::vec3( car * glm::vec4( from, 1.0f ) );
				c.floor = c.position.y;
				c.velocity = carVelocity * Random( 0.2f, 0.45f ) + turn * push;		// it stays in the air the tyres threw it into
				c.age = 0.0f;
				c.life = Random( 1.2f, 2.4f ) * (0.7f + 0.3f * scale);
				c.start = Random( 50.0f, 80.0f );
				c.end = c.start + Random( 80.0f, 150.0f ) * scale;
				c.seed = Random( 0.0f, 1.0f );
				c.shade = Random( 0.9f, 1.08f );
				dust[dustCount++] = c;
			}
		}
	}
	else
		for (int w = 0; w < 4; w++)
			dustDue[w] = 0.0f;
}

unsigned Particles::Build( ParticleVertex *out, const glm::mat4 &view, unsigned *dustVertices ) const
{
	ParticleVertex *start = out;
	const glm::mat4 toWorld = glm::inverse( view );
	const glm::vec3 camera( toWorld[3] );
	const glm::vec3 right( view[0][0], view[1][0], view[2][0] );
	const glm::vec3 up( view[0][1], view[1][1], view[2][1] );

	// The clouds far to near, so that each is laid over those behind it
	int order[MAX_DUST];
	float distance[MAX_DUST];
	for (int i = 0; i < dustCount; i++)
	{
		order[i] = i;
		distance[i] = glm::length( dust[i].position - camera );
	}
	std::sort( order, order + dustCount, [&distance]( int a, int b ) { return distance[a] > distance[b]; } );
	const float corners[4][2] = { { -1.0f, -1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f }, { -1.0f, 1.0f } };
	for (int k = 0; k < dustCount; k++)
	{
		const Cloud &c = dust[order[k]];
		float t = c.age / c.life;
		float size = c.start + (c.end - c.start) * (1.0f - (1.0f - t) * (1.0f - t));
		glm::vec3 centre = c.position;
		centre.y = std::max( centre.y, c.floor + size * 0.45f );		// sitting on the ground as it grows
		float fadeIn = std::min( 1.0f, c.age / 0.05f );		// at once: at speed the car soon leaves it behind
		float alpha = fadeIn * powf( 1.0f - t, 1.5f ) * 0.45f;
		// thinner when the camera is in it, so that it doesn't cover the picture
		float away = glm::length( centre - camera );
		alpha *= std::min( 1.0f, std::max( 0.0f, (away - size * 0.6f) / (size * 1.2f) ) );
		if (alpha <= 0.002f)
			continue;
		glm::vec4 colour( DUST_COLOUR * c.shade, alpha );
		glm::vec3 p[4];
		for (int j = 0; j < 4; j++)
			p[j] = centre + right * (corners[j][0] * size) + up * (corners[j][1] * size);
		AddQuad( out, p, corners, c.seed, colour );
	}
	*dustVertices = static_cast<unsigned>( out - start );

	// The sparks: streaks along the way they move past the camera, hot white to orange
	for (int i = 0; i < sparkCount; i++)
	{
		const Spark &s = sparks[i];
		float t = s.age / s.life;
		glm::vec3 moving = s.velocity - carVelocity;		// the camera moves with the car
		glm::vec3 streak = -moving * SPARK_STREAK;
		float length = glm::length( streak );
		if (length > SPARK_STREAK_MAX)
			streak *= SPARK_STREAK_MAX / length;
		if (length < 1e-3f)
			streak = -up * SPARK_WIDTH;
		glm::vec3 head = s.position, tail = s.position + streak;
		glm::vec3 along = glm::normalize( tail - head );
		glm::vec3 across = glm::cross( along, glm::normalize( camera - head ) );
		float acrossLength = glm::length( across );
		across = acrossLength > 1e-3f ? across / acrossLength * SPARK_WIDTH : right * SPARK_WIDTH;
		head -= along * SPARK_WIDTH;
		glm::vec3 hot( 1.0f, 0.95f, 0.75f ), cool( 1.0f, 0.5f, 0.12f );
		glm::vec4 colour( hot + (cool - hot) * t, (1.0f - t * t) * 1.6f );
		glm::vec3 p[4] = { head - across, head + across, tail + across, tail - across };
		const float uv[4][2] = { { -1.0f, -1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f }, { -1.0f, 1.0f } };
		AddQuad( out, p, uv, -1.0f, colour );
	}
	return static_cast<unsigned>( out - start );
}
