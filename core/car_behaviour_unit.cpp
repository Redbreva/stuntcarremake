/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// Compiles Car_Behaviour.cpp unchanged, with a function after it that can read its private
// variables for replay checksums (core/replay.h). Its calls to rand() go to stunt_rand().

#include "dxstdafx.h"
#include <stdlib.h>
#include "core/replay.h"

#define rand stunt_rand
#include "../Car_Behaviour.cpp"
#undef rand

// The steering the car is using: -15 left, 15 right, 0 straight; 0 too when the wheels are off
// the road or on the chains, where the game ignores it (left_right_value, set in CarControl)
long PlayerSteering( void )
{
	return left_right_value;
}

// For the hi-res picture: how far each of the car's three wheel points (front left, front right and
// the rear, between the back wheels) is below the road, as the physics finds it (road height less
// the wheel's height, 16 to a drawing unit; below 0 above the road). The road pushes back on them:
// that is the car's only suspension, so the wheels sink into the road, by a lot on a hard landing.
// drawn_y: where the car is drawn (player1_y). LimitViewpointY may have drawn it higher than the
// physics has it, keeping the view out of the road; the depths are from there.
// broken: wrecked, the wheels lowered by wreck_wheel_height_reduction
void PlayerWheelDepths( long drawn_y, long depth[3], bool *broken )
{
	long raised = ((-drawn_y / LOCAL_Y_FACTOR) - player_y) >> 8;
	if (raised < 0)
		raised = 0;
	depth[0] = front_left_road_height - front_left_actual_height - raised;
	depth[1] = front_right_road_height - front_right_actual_height - raised;
	depth[2] = rear_road_height - rear_actual_height - raised;
	*broken = WRECKED;
}

bool PlayerOnChains( void )
{
	return on_chains != 0;
}

// For the hi-res audio: the engine's revs, the car's sideways speed, whether it is on the road,
// and whether the accelerator is down
void PlayerSoundValues( long *revs, long *slide, long *onRoad, long *accel )
{
	*revs = engineRevs;
	*slide = player_x_speed;
	*onRoad = touching_road;
	*accel = accelerate;
}

// For the hi-res audio: the edge of the track a wheel has just gone over, on the ticks the car
// moves (which_side_byte, cleared after DrawSparks): -1 the left edge, 1 the right, 0 neither
int PlayerEdgeSide( void )
{
	return which_side_byte == 0x80 ? -1 : (which_side_byte == 0x40 ? 1 : 0);
}

// The variables checked by reference/fidelity-check/shim.c, in the same order
void HashCarState( ReplayHash *hash )
{
	REPLAY_VAR( hash, accelerate );
	REPLAY_VAR( hash, accelerating );
	REPLAY_VAR( hash, at_side_byte );
	REPLAY_VAR( hash, boostReserve );
	REPLAY_VAR( hash, boostUnit );
	REPLAY_VAR( hash, boost_unit_value );
	REPLAY_VAR( hash, brake );
	REPLAY_VAR( hash, car_collision_x_acceleration );
	REPLAY_VAR( hash, car_collision_y_acceleration );
	REPLAY_VAR( hash, car_collision_z_acceleration );
	REPLAY_VAR( hash, car_to_road_collision_z_acceleration );
	REPLAY_VAR( hash, damaged );
	REPLAY_VAR( hash, damaged_count );
	REPLAY_VAR( hash, damaged_limit );
	REPLAY_VAR( hash, damage_value );
	REPLAY_VAR( hash, distance_off_road );
	REPLAY_VAR( hash, engineFluctuation );
	REPLAY_VAR( hash, engine_power );
	REPLAY_VAR( hash, engineRevs );
	REPLAY_VAR( hash, engineRevsChange );
	REPLAY_VAR( hash, engine_z_acceleration );
	REPLAY_VAR( hash, fourteen_frames_elapsed );
	REPLAY_VAR( hash, front_difference_below_road );
	REPLAY_VAR( hash, front_left_actual_height );
	REPLAY_VAR( hash, front_left_amount_below_road );
	REPLAY_VAR( hash, front_left_damage );
	REPLAY_VAR( hash, front_left_road_height );
	REPLAY_VAR( hash, front_left_wheel_speed );
	REPLAY_VAR( hash, front_left_wheel_x_offset );
	REPLAY_VAR( hash, front_left_wheel_z_offset );
	REPLAY_VAR( hash, front_right_actual_height );
	REPLAY_VAR( hash, front_right_amount_below_road );
	REPLAY_VAR( hash, front_right_damage );
	REPLAY_VAR( hash, front_right_road_height );
	REPLAY_VAR( hash, front_right_wheel_speed );
	REPLAY_VAR( hash, front_right_wheel_x_offset );
	REPLAY_VAR( hash, front_right_wheel_z_offset );
	REPLAY_VAR( hash, gravity_x_acceleration );
	REPLAY_VAR( hash, gravity_y_acceleration );
	REPLAY_VAR( hash, gravity_z_acceleration );
	REPLAY_VAR( hash, grounded_count );
	REPLAY_VAR( hash, grounded_delay );
	REPLAY_VAR( hash, INITIALISE_PLAYER );
	REPLAY_VAR( hash, lapNumber );
	REPLAY_VAR( hash, left_right_value );
	REPLAY_VAR( hash, leftwheel_angle );
	REPLAY_VAR( hash, new_damage );
	REPLAY_VAR( hash, nholes );
	REPLAY_VAR( hash, off_left );
	REPLAY_VAR( hash, off_map_status );
	REPLAY_VAR( hash, off_right );
	REPLAY_VAR( hash, off_track_count );
	REPLAY_VAR( hash, old_front_left_difference );
	REPLAY_VAR( hash, old_front_right_difference );
	REPLAY_VAR( hash, old_rear_difference );
	REPLAY_VAR( hash, opponents_current_piece );
	REPLAY_VAR( hash, overall_difference_below_road );
	REPLAY_VAR( hash, player_current_piece );
	REPLAY_VAR( hash, player_current_segment );
	REPLAY_VAR( hash, player_distance_off_road );
	REPLAY_VAR( hash, playerLapNumber );
	REPLAY_VAR( hash, players_distance_into_section );
	REPLAY_VAR( hash, players_road_x_position );
	REPLAY_VAR( hash, player_world_x_speed );
	REPLAY_VAR( hash, player_world_y_speed );
	REPLAY_VAR( hash, player_world_z_speed );
	REPLAY_VAR( hash, player_x );
	REPLAY_VAR( hash, player_x_acceleration );
	REPLAY_VAR( hash, player_x_angle );
	REPLAY_VAR( hash, player_x_rotation_speed );
	REPLAY_VAR( hash, player_x_speed );
	REPLAY_VAR( hash, player_y );
	REPLAY_VAR( hash, player_y_acceleration );
	REPLAY_VAR( hash, player_y_angle );
	REPLAY_VAR( hash, player_y_rotation_acceleration );
	REPLAY_VAR( hash, player_y_rotation_speed );
	REPLAY_VAR( hash, player_z );
	REPLAY_VAR( hash, player_z_acceleration );
	REPLAY_VAR( hash, player_z_angle );
	REPLAY_VAR( hash, player_z_rotation_speed );
	REPLAY_VAR( hash, player_z_speed );
	REPLAY_VAR( hash, raceFinished );
	REPLAY_VAR( hash, raceWon );
	if (bWreckEndsRace)			// with --wreck only: the older recordings' checksums don't have them
	{
		REPLAY_VAR( hash, carWrecked );
		REPLAY_VAR( hash, wreck_wheel_height_reduction );
	}
	if (bFastFalls)
		REPLAY_VAR( hash, fall_rate );
	if (bCrane)					// with --crane only, for the same reason
	{
		REPLAY_VAR( hash, on_chains );
		REPLAY_VAR( hash, chains_countdown );
		REPLAY_VAR( hash, swing_from_left );
		REPLAY_VAR( hash, swing_magnitude );
		REPLAY_VAR( hash, chains_y );
	}
	REPLAY_VAR( hash, rear_actual_height );
	REPLAY_VAR( hash, rear_amount_below_road );
	REPLAY_VAR( hash, rear_damage );
	REPLAY_VAR( hash, rear_road_height );
	REPLAY_VAR( hash, rear_wheel_surface_x_position );
	REPLAY_VAR( hash, rear_wheel_x_offset );
	REPLAY_VAR( hash, rear_wheel_z_offset );
	REPLAY_VAR( hash, rightwheel_angle );
	REPLAY_VAR( hash, road_cushion_value );
	REPLAY_VAR( hash, smaller_limit_required );
	REPLAY_VAR( hash, smashed_countdown );
	REPLAY_VAR( hash, total_world_x_acceleration );
	REPLAY_VAR( hash, total_world_y_acceleration );
	REPLAY_VAR( hash, total_world_z_acceleration );
	REPLAY_VAR( hash, wheel_off_road );
	REPLAY_VAR( hash, which_side_byte );
}
