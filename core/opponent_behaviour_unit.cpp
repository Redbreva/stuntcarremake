/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// Compiles Opponent_Behaviour.cpp unchanged, with a function after it that can read its
// private variables for replay checksums (core/replay.h) and the hi-res audio. Its calls to rand() go to stunt_rand().

#include "dxstdafx.h"
#include <stdlib.h>
#include "core/replay.h"

#define rand stunt_rand
#include "../Opponent_Behaviour.cpp"
#undef rand

// For the hi-res audio: the opponent's forward speed, and how hard its engine pushes (negative:
// braking; 0: in the air)
void OpponentSoundValues( long *speed, long *acceleration )
{
	*speed = opponents_z_speed;
	*acceleration = opponents_engine_z_acceleration;
}

void HashOpponentState( ReplayHash *hash )
{
	REPLAY_VAR( hash, B1bb9d );
	REPLAY_VAR( hash, B1bbbd );
	REPLAY_VAR( hash, B1bbbe );
	REPLAY_VAR( hash, B1bbc2 );
	REPLAY_VAR( hash, B1bbc3 );
	REPLAY_VAR( hash, B1bbeb );
	REPLAY_VAR( hash, cars_collided );
	REPLAY_VAR( hash, cars_collided_delay );
	REPLAY_VAR( hash, car_to_car_x_acceleration );
	REPLAY_VAR( hash, car_to_car_y_acceleration );
	REPLAY_VAR( hash, car_to_car_z_acceleration );
	REPLAY_VAR( hash, difference_between_players );
	REPLAY_VAR( hash, opp_engine_power );
	REPLAY_VAR( hash, opp_front_road_pos_y );
	REPLAY_VAR( hash, opp_old_front_difference );
	REPLAY_VAR( hash, opp_old_rear_left_difference );
	REPLAY_VAR( hash, opp_old_rear_right_difference );
	REPLAY_VAR( hash, opponents_distance_into_section );
	REPLAY_VAR( hash, opponents_engine_z_acceleration );
	REPLAY_VAR( hash, opponentsID );
	REPLAY_VAR( hash, opponents_max_speed );
	REPLAY_VAR( hash, opponents_road_x_position );
	REPLAY_VAR( hash, opponents_suggested_road_x_position );
	REPLAY_VAR( hash, opponents_z_speed );
	REPLAY_VAR( hash, opp_touching_road );
	REPLAY_VAR( hash, opp_y_speed );
	REPLAY_VAR( hash, smallest_distance_between_players );
}
