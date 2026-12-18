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
#include "Car.h"

#include <math.h>

// Game variables shared between files
extern GameModeType GameMode;
extern long TrackID, bTrackDrawMode, NumTrackPieces, StartLinePiece;
extern TRACK_PIECE Track[MAX_PIECES_PER_TRACK];
extern bool bSuperLeague, bPaused, raceFinished, raceWon, carWrecked;
extern double gameStartTime, gameEndTime;
extern long new_damage, nholes, boostReserve, boost_activated;
extern long StandardBoost, SuperBoost;
extern long leftwheel_angle, rightwheel_angle;
extern long front_left_amount_below_road, front_right_amount_below_road;
extern long player_current_piece, player_current_segment;
extern long lapNumber[NUM_CARS];
extern long opponentsID, opponents_current_piece;
extern bool opponent_behind_player;
long PlayerSteering( void );		// core/car_behaviour_unit.cpp
bool PlayerOnChains( void );
int PlayerEdgeSide( void );
void PlayerWheelDepths( long drawn_y, long depth[3], bool *broken );
extern bool bCrane, drop_start_done;	// Car_Behaviour.cpp
void PlayerSoundValues( long *revs, long *slide, long *onRoad, long *accelerate );
void OpponentSoundValues( long *speed, long *acceleration );	// core/opponent_behaviour_unit.cpp

const GameState &CurrentGameState( void )
{
	static GameState state;

	FillMainState( &state );

	state.player.speed = CalculateDisplaySpeed();
	state.player.damage = new_damage;
	state.player.holes = nholes;
	state.player.boost_left = boostReserve;
	state.player.boost_full = bSuperLeague ? SuperBoost : StandardBoost;		// as StuntCarRacer.cpp sets it at the start
	state.player.boost_on = boost_activated;
	state.player.on_chains = PlayerOnChains();
	state.player.steering = PlayerSteering();
	state.player.left_wheel_angle = leftwheel_angle;
	state.player.right_wheel_angle = rightwheel_angle;
	state.player.front_left_below_road = front_left_amount_below_road;
	state.player.front_right_below_road = front_right_amount_below_road;
	state.player.piece = player_current_piece;
	state.player.segment = player_current_segment;
	state.player.lap = lapNumber[PLAYER];
	long onRoad, accelerate;
	PlayerSoundValues( &state.player.revs, &state.player.slide, &onRoad, &accelerate );
	state.player.on_road = onRoad != 0;
	state.player.accelerating = accelerate != 0;
	state.player.edge_side = PlayerEdgeSide();
	state.player.sparks = SparksShown( &state.player.spark_ferocity );
	PlayerWheelDepths( state.player.car.y, state.player.wheel_depth, &state.player.wheels_broken );

	state.opponent.id = opponentsID;
	state.opponent.piece = opponents_current_piece;
	state.opponent.distance = CalculateOpponentsDistance();
	state.opponent.behind = opponent_behind_player;
	long acceleration;
	OpponentSoundValues( &state.opponent.speed, &acceleration );
	state.opponent.accelerating = acceleration > 0;
	state.opponent.on_chains = bCrane && !drop_start_done;

	state.race.mode = static_cast<int>(GameMode);
	state.race.track = TrackID;
	state.race.super_league = bSuperLeague;
	state.race.finished = raceFinished;
	state.race.won = raceWon;
	state.race.wrecked = carWrecked;
	state.race.crane_prompt = CranePrompt();
	state.race.paused = bPaused;
	state.race.track_draw_mode = bTrackDrawMode;
	state.race.start_piece = StartLinePiece;
	state.race.start_time = gameStartTime;
	state.race.end_time = gameEndTime;

	return state;
}

// Larger changes than these in one step are not driving: the same limits as render/smooth.cpp
#define CUT_DISTANCE	(1100.0)				// drawing units
#define CUT_ANGLE		(D3DX_PI / 3.0)

static GameSteps steps;
static long stepsStored = 0;				// 0 to 2
static bool cutNext = false;				// the next step doesn't follow from the one before

static double AngleChange( double from, double to )
{
	return remainder( to - from, 2.0 * D3DX_PI );
}

static double Radians( long angle )
{
	return angle * (2.0 * D3DX_PI) / MAX_ANGLE;
}

static bool IsCut( double dx, double dy, double dz, double dxa, double dya, double dza )
{
	return (dx*dx + dy*dy + dz*dz > CUT_DISTANCE*CUT_DISTANCE) ||
		   (fabs( dxa ) > CUT_ANGLE) || (fabs( dya ) > CUT_ANGLE) || (fabs( dza ) > CUT_ANGLE);
}

static bool CarCut( const CarView &from, const CarView &to )
{
	const double units = 1 << LOG_PRECISION;
	return IsCut( (to.x - from.x) / units, (to.y - from.y) / units, (to.z - from.z) / units,
				  AngleChange( Radians( from.x_angle ), Radians( to.x_angle ) ),
				  AngleChange( Radians( from.y_angle ), Radians( to.y_angle ) ),
				  AngleChange( Radians( from.z_angle ), Radians( to.z_angle ) ) );
}

static bool OpponentCut( const OpponentView &from, const OpponentView &to )
{
	const double units = 1 << LOG_PRECISION;
	return IsCut( (to.x - from.x) / units, (to.y - from.y) / units, (to.z - from.z) / units,
				  AngleChange( from.x_angle, to.x_angle ), AngleChange( from.y_angle, to.y_angle ),
				  AngleChange( from.z_angle, to.z_angle ) );
}

const GameSteps &RecentGameSteps( void )
{
	return steps;
}

// Kept in step with SmoothTick (StuntCarRacer.cpp), which does the same for the classic renderer
void RecordGameStep( bool moved, bool cut )
{
	static long screen = -1;
	if (screen != GameScreen( GameMode ))
	{
		screen = GameScreen( GameMode );
		stepsStored = 0;
		steps.known = false;
	}

	if (moved)
	{
		steps.previous = steps.latest;
		steps.latest = CurrentGameState();
		if (stepsStored < 2)
			++stepsStored;
		steps.known = (stepsStored == 2);
		steps.player_cut = cutNext || CarCut( steps.previous.player.car, steps.latest.player.car );
		steps.opponent_cut = OpponentCut( steps.previous.opponent, steps.latest.opponent );
		cutNext = false;
	}

	if (cut)
		cutNext = true;
}

const TRACK_PIECE *TrackPieces( long *count )
{
	if (count)
		*count = NumTrackPieces;
	return Track;
}
