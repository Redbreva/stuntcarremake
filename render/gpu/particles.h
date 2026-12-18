/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// Sparks and dust clouds for the hi-res renderer, in 3D from the car that makes them: sparks from
// its side when it scrapes over the track's edge, or from underneath when it drags along wrecked;
// dust from its wheels when it's off the track. The game says when and how fiercely, as it does
// for the classic picture (GameState: player.sparks, spark_ferocity, edge_side); where they go is
// worked out here, picture by picture. Only to look at: they have their own random numbers, and
// the game never sees them.

#ifndef _RENDER_GPU_PARTICLES_H_
#define _RENDER_GPU_PARTICLES_H_

#include <glm/glm.hpp>

// The same layout as the renderer's SolidVertex, so that they're drawn with solid.vert. The
// normal carries where on the shape a point is instead (shaders/particle.frag)
struct ParticleVertex
{
	float x, y, z;
	float nx, ny, nz;
	float r, g, b, a;
};

const int MAX_SPARKS = 600, MAX_DUST = 400;
const unsigned MAX_PARTICLE_VERTICES = (MAX_SPARKS + MAX_DUST) * 6;

class Particles
{
public:
	Particles();

	// All gone: a new race, or the car put back on the track
	void Clear( void );

	// Move them on by seconds of game time, and add new ones where the game wants them. kind: 0
	// none, 1 sparks, 2 dust (GameState's player.sparks); side: the edge being scraped, -1 left,
	// 1 right, 0 none (dragging wrecked). car: where the car is drawn (CarMatrix, with its lift);
	// wheels: the wheels' centres in the car (CarModel), standing on ground (CAR_GROUND)
	void Update( float seconds, int kind, long ferocity, int side, const glm::mat4 &car, const glm::vec3 wheels[4], float ground );

	// Their shapes, facing the camera: the dust clouds far to near, then the sparks. Returns how many
	// vertices in all; dust: how many of them are the dust's (drawn first, laid over what's behind
	// them; the sparks after, added to it)
	unsigned Build( ParticleVertex *out, const glm::mat4 &view, unsigned *dust ) const;

	bool Empty( void ) const { return sparkCount == 0 && dustCount == 0; }

private:
	struct Spark
	{
		glm::vec3 position, velocity;
		float age, life;
	};
	struct Cloud
	{
		glm::vec3 position, velocity;
		float age, life;
		float floor;				// the ground's height where it started: it doesn't sink into it
		float start, end;			// its size (half its width), when new and when gone
		float seed, shade;
	};

	Spark sparks[MAX_SPARKS];
	Cloud dust[MAX_DUST];
	int sparkCount, dustCount;
	float sparksDue, dustDue[4];	// part of a new one, carried over to the next picture
	glm::vec3 carVelocity, lastCar;
	bool carKnown;
	unsigned seed;

	float Random( float from, float to );
};

#endif
