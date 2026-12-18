/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// A read-only view of the game, for drawing it: the cars, the camera, the dashboard and the
// race. Values are in the game's own units, copied from its variables, so nothing is rounded
// or converted on the way. Reading has no side effects and can be done any number of times.

#ifndef _GAME_STATE
#define _GAME_STATE

#include "dxstdafx.h"	// the base types Track.h needs
#include "Track.h"

struct CarView
{
	long x, y, z;						// world position, fixed point (>> LOG_PRECISION for drawing units; draw at -y)
	long x_angle, y_angle, z_angle;		// 0 to 65535 for a full turn
};

struct OpponentView
{
	long x, y, z;
	float x_angle, y_angle, z_angle;	// radians: the game keeps the opponent's angles this way
	long id;							// 0 to 10, or NO_OPPONENT
	long piece;							// track piece the opponent is on
	long distance;						// as on the dashboard (CalculateOpponentsDistance)
	bool behind;						// the opponent is behind the player
	// for the hi-res audio
	long speed;							// opponents_z_speed: its forward speed, in player_z_speed's units
	bool accelerating;					// its engine is pushing it on (not braking, nor in the air)
	bool on_chains;						// waiting above the track for the player's drop start (--crane)
};

struct CameraView
{
	long x, y, z;						// x and z are in drawing units already, y is still fixed point
	long x_angle, y_angle, z_angle;
	bool outside;						// outside view (behind the car) instead of the cockpit
	long target_x, target_y, target_z;	// track menu and preview only: the view looks from the camera
										// to here instead of using the angles (drawing units)
};

struct PlayerView
{
	CarView car;
	long speed;							// speed bar value (CalculateDisplaySpeed)
	long damage;						// crack in the roll cage (new_damage)
	long holes;							// holes in the roll cage (nholes)
	long boost_left;					// boostReserve
	long boost_full;					// what the race started with (the track's StandardBoost or SuperBoost)
	long boost_on;						// boost_activated: the flames are showing
	bool on_chains;						// hanging from the crane (--crane)
	long steering;						// left_right_value: -15 left, 15 right, 0 straight or off the road
	long left_wheel_angle, right_wheel_angle;
	long front_left_below_road, front_right_below_road;	// for the cockpit wheels
	long piece, segment;				// track piece and segment the player is on
	long lap;							// lapNumber[PLAYER]
	// for the hi-res audio
	long revs;							// engineRevs: 0 to 4782
	long slide;							// player_x_speed: the car's sideways speed
	bool on_road;						// touching_road
	bool accelerating;					// the accelerator is down (accelerate)
	int edge_side;						// the track edge a wheel has just gone over: -1 left, 1 right, 0 neither
										// (which_side_byte; set only on the ticks the car moves)
	int sparks;							// what the classic picture draws for the latest physics step (Car.cpp):
										// 0 nothing, 1 sparks (scraping an edge, or dragging wrecked), 2 dust clouds
	long spark_ferocity;				// how fierce: from the speed, 1 to 50 for sparks, up to 16 for dust
	long wheel_depth[3];				// how far below the road the wheels are, as drawn: front left, front
										// right, rear (between the back wheels); 16 to a drawing unit, below 0
										// above it. The game's only suspension (PlayerWheelDepths)
	bool wheels_broken;					// wrecked: the wheels are lowered, so the car sits on the road
};

struct RaceView
{
	int mode;							// GameModeType: TRACK_MENU, TRACK_PREVIEW, GAME_IN_PROGRESS, GAME_OVER
	long track;							// LITTLE_RAMP to ROLLER_COASTER, or NO_TRACK
	bool super_league;
	bool finished, won;
	bool wrecked;						// the player's car is wrecked, which lost the race (--wreck)
	long crane_prompt;					// CranePrompt: 1 the crane is about to drop the car, 2 when boost is pressed
	bool paused;
	long track_draw_mode;				// bTrackDrawMode
	long start_piece;					// the start line is at the end of this piece (StartLinePiece)
	float speed;						// how fast the game runs: 1 is normal (F9 and F10)
	double start_time, end_time;		// DXUTGetTime() at the start and end of the race
};

struct GameState
{
	PlayerView player;
	OpponentView opponent;
	CameraView camera;
	RaceView race;
};

// The game as it is now
const GameState &CurrentGameState( void );

// The game at its last two physics steps, during a race. The game moves the cars only once every
// few ticks (frameGap, 6 as on the Amiga), so a renderer that draws more often draws between
// these two, at the fraction DrawFrame is given (render/IRenderer.h). Only the moving parts
// (camera, player, opponent) are worth drawing between; the rest is the same in both.
struct GameSteps
{
	GameState previous, latest;
	bool known;							// both steps are from this race or menu; if not, draw the game as it is now
	bool player_cut;					// the player's car (and so the camera) jumped between the two steps:
										// a new race, or put back on the track. Draw the latest step
	bool opponent_cut;					// the same for the opponent's car
};

const GameSteps &RecentGameSteps( void );

// The screen a game mode is drawn as: a finished race (GAME_OVER, 3) is still the race (2)
inline long GameScreen( long mode ) { return mode == 3 ? 2 : mode; }

// Called by the main loops after every game tick (StuntCarRacer.cpp). moved: the physics ran on
// this tick (bFrameMoved). cut: the player's car is being put somewhere new, so the next step
// doesn't follow from this one. Only reads the game.
void RecordGameStep( bool moved, bool cut );

// The current track's pieces (the game's own Track[] array) and how many there are
const TRACK_PIECE *TrackPieces( long *count );

// Filled in StuntCarRacer.cpp, whose variables are private to it: player and opponent
// positions and angles, and the camera
void FillMainState( GameState *state );

#endif	/* _GAME_STATE */
