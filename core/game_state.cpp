/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

#include "dxstdafx.h"
#include "StuntCarRacer.h"
#include "Car_Behaviour.h"
#include "Opponent_Behaviour.h"
#include "core/GameState.h"

// Game variables shared between files
extern GameModeType GameMode;
extern long TrackID, bTrackDrawMode, NumTrackPieces, StartLinePiece;
extern TRACK_PIECE Track[MAX_PIECES_PER_TRACK];
extern bool bSuperLeague, bPaused, raceFinished, raceWon;
extern double gameStartTime, gameEndTime;
extern long new_damage, nholes, boostReserve, boost_activated;
extern long leftwheel_angle, rightwheel_angle;
extern long front_left_amount_below_road, front_right_amount_below_road;
extern long player_current_piece, player_current_segment;
extern long lapNumber[NUM_CARS];
extern long opponentsID, opponents_current_piece;
extern bool opponent_behind_player;

const GameState &CurrentGameState( void )
{
	static GameState state;

	FillMainState( &state );

	state.player.speed = CalculateDisplaySpeed();
	state.player.damage = new_damage;
	state.player.holes = nholes;
	state.player.boost_left = boostReserve;
	state.player.boost_on = boost_activated;
	state.player.left_wheel_angle = leftwheel_angle;
	state.player.right_wheel_angle = rightwheel_angle;
	state.player.front_left_below_road = front_left_amount_below_road;
	state.player.front_right_below_road = front_right_amount_below_road;
	state.player.piece = player_current_piece;
	state.player.segment = player_current_segment;
	state.player.lap = lapNumber[PLAYER];

	state.opponent.id = opponentsID;
	state.opponent.piece = opponents_current_piece;
	state.opponent.distance = CalculateOpponentsDistance();
	state.opponent.behind = opponent_behind_player;

	state.race.mode = static_cast<int>(GameMode);
	state.race.track = TrackID;
	state.race.super_league = bSuperLeague;
	state.race.finished = raceFinished;
	state.race.won = raceWon;
	state.race.paused = bPaused;
	state.race.track_draw_mode = bTrackDrawMode;
	state.race.start_piece = StartLinePiece;
	state.race.start_time = gameStartTime;
	state.race.end_time = gameEndTime;

	return state;
}

const TRACK_PIECE *TrackPieces( long *count )
{
	if (count)
		*count = NumTrackPieces;
	return Track;
}
