/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

#include <math.h>
#include <glm/gtc/matrix_transform.hpp>
#include "render/camera.h"

float Radians( long angle ) { return AngleRadians( angle ); }

// Poses are made from the game's values exactly as the drawing code always has, so a pose taken
// straight from the game draws the same as before.
Pose CameraPose( const CameraView &c )
{
	// x and z are already in drawing units; y is still fixed point
	Pose p = { static_cast<float>(c.x), static_cast<float>(c.y >> LOG_PRECISION_BITS), static_cast<float>(c.z),
			   Radians( c.x_angle ), Radians( c.y_angle ), Radians( c.z_angle ) };
	return p;
}

Pose CarPose( const CarView &c )
{
	Pose p = { static_cast<float>(c.x >> LOG_PRECISION_BITS), static_cast<float>(-c.y >> LOG_PRECISION_BITS),
			   static_cast<float>(c.z >> LOG_PRECISION_BITS), c.x_angle, c.y_angle, c.z_angle };
	return p;
}

// Difference between two angles, the short way round
static float AngleChange( float from, float to )
{
	return remainderf( to - from, 2 * kPi );
}

// amount: 0 at from, 1 at to. Worked out back from to, so that 1 gives exactly to
Pose Between( const Pose &from, const Pose &to, float amount )
{
	float back = 1.0f - amount;
	Pose p = { to.x - (to.x - from.x) * back, to.y - (to.y - from.y) * back, to.z - (to.z - from.z) * back,
			   to.x_angle - AngleChange( from.x_angle, to.x_angle ) * back,
			   to.y_angle - AngleChange( from.y_angle, to.y_angle ) * back,
			   to.z_angle - AngleChange( from.z_angle, to.z_angle ) * back };
	return p;
}

// The track menu and preview look at a point (D3DXMatrixLookAtLH is glm::lookAt in dx_linux)
static glm::vec3 LookFrom( const CameraView &camera )
{
	return glm::vec3( static_cast<float>(camera.x), static_cast<float>(-camera.y >> LOG_PRECISION_BITS), static_cast<float>(camera.z) );
}

static glm::vec3 LookTo( const CameraView &camera )
{
	return glm::vec3( static_cast<float>(camera.target_x), static_cast<float>(camera.target_y), static_cast<float>(camera.target_z) );
}

// back: 0 at to, 1 at from
static glm::mat4 LookAtMatrix( const CameraView &from, const CameraView &to, float back )
{
	return glm::lookAt( LookFrom( to ) - (LookFrom( to ) - LookFrom( from )) * back,
						LookTo( to ) - (LookTo( to ) - LookTo( from )) * back, glm::vec3( 0, 1, 0 ) );
}

// The classic view (OnFrameMove): move to the viewpoint, then turn. Its last step,
// D3DXMatrixScaling(1, -1, 1), is a translation in dx_linux, so it is one here too.
static glm::mat4 ViewMatrix( const Pose &camera )
{
	float xa = -camera.x_angle, ya = -camera.y_angle, za = -camera.z_angle;
	glm::mat4 m = glm::translate( glm::mat4( 1.0f ), glm::vec3( 1, -1, 1 ) );
	m = glm::rotate( m, -za, glm::vec3( 0, 0, 1 ) );
	m = glm::rotate( m, -xa, glm::vec3( 1, 0, 0 ) );
	m = glm::rotate( m, ya + kPi, glm::vec3( 0, 1, 0 ) );
	return glm::translate( m, glm::vec3( -camera.x, camera.y, -camera.z ) );
}

ScenePoses PosesFor( const GameState &state, double fraction, int view )
{
	ScenePoses s;
	s.racing = (state.race.mode == 2 || state.race.mode == 3);	// GAME_IN_PROGRESS, GAME_OVER

	// Where the camera and the cars are: the game as it is now, or part way between its last
	// two steps (the latest is the game as it is now: the cars only move at a step)
	const ViewOf &v = state.views[view];
	s.camera = CameraPose( v.camera );
	s.car_count = state.car_count;
	for (int c = 0; c < state.car_count; c++)
		s.cars[c] = CarPose( state.cars[c] );
	const GameSteps &steps = RecentGameSteps();
	const bool lookAt = !s.racing;			// the track menu and preview
	bool between = steps.known && fraction < 1.0 && GameScreen( steps.latest.race.mode ) == GameScreen( state.race.mode ) &&
				   steps.latest.car_count == state.car_count && steps.previous.car_count == state.car_count &&
				   view < steps.latest.view_count && view < steps.previous.view_count;
	if (between)
	{
		float amount = static_cast<float>(fraction < 0.0 ? 0.0 : fraction);
		const CameraView &from = steps.previous.views[view].camera, &to = steps.latest.views[view].camera;
		if (lookAt)
		{
			// the preview's camera follows the car being raced
			int rival = state.drivers[v.driver].rival;
			float followed = rival < 0 || steps.cut[rival] ? 1.0f : amount;
			s.view = LookAtMatrix( from, to, 1.0f - followed );
		}
		else
			s.camera = Between( CameraPose( from ), CameraPose( to ), steps.cut[v.car] ? 1.0f : amount );
		for (int c = 0; c < state.car_count; c++)
			s.cars[c] = Between( CarPose( steps.previous.cars[c] ), CarPose( steps.latest.cars[c] ), steps.cut[c] ? 1.0f : amount );
	}

	if (!lookAt)
		s.view = ViewMatrix( s.camera );
	else if (!between)
		s.view = LookAtMatrix( v.camera, v.camera, 0.0f );
	return s;
}

glm::mat4 CarMatrix( const glm::mat4 &view, const Pose &car, float lift )
{
	glm::mat4 m = glm::translate( view, glm::vec3( car.x, car.y + lift, car.z ) );
	m = glm::rotate( m, car.y_angle, glm::vec3( 0, 1, 0 ) );
	m = glm::rotate( m, car.x_angle, glm::vec3( 1, 0, 0 ) );
	return glm::rotate( m, car.z_angle, glm::vec3( 0, 0, 1 ) );
}
