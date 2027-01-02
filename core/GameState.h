/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// A read-only view of the game, for drawing it and its sounds: the cars, the players' dashboards,
// the views on the window and the race. Values are in the game's own units, copied from its
// variables, so nothing is rounded on the way (only the player's angles are turned into radians,
// as the drawing code always has). Reading has no side effects and can be done any number of times.
//
// The game fills two cars (the player's and the opponent's), one driver and one view. The lists
// leave room for more cars, players and views (split screen) later, without changing their shape.

#ifndef _GAME_STATE
#define _GAME_STATE

#include "dxstdafx.h"	// the base types Track.h needs
#include "Track.h"

#define MAX_CARS	8
#define MAX_DRIVERS	4					// people playing: one dashboard each
#define MAX_VIEWS	4

// Today's game: which car is which in cars[]
enum { PLAYER_CAR = 0, OPPONENT_CAR = 1 };

enum CarRole { CAR_PLAYER, CAR_OPPONENT };	// later: more players, more computer drivers

// The game's angles (0 to 65535 for a full turn) in radians, worked out as the drawing code does
inline float AngleRadians( long angle ) { return (static_cast<float>(angle) * 2 * 3.14159265358979f) / 65536.0f; }

// A car on the track, whoever drives it
struct CarView
{
	CarRole role;
	long x, y, z;						// world position, fixed point (>> LOG_PRECISION for drawing units; draw at -y)
	float x_angle, y_angle, z_angle;	// radians
	long id;							// a computer driver's name and car: 0 to 10 (opponentNames[]), or NO_OPPONENT
	long piece;							// track piece the car is on
	long lap;							// lapNumber[]
	// lap times, on race.clock (worked out from when lap changes, for the dashboard)
	float lap_started;					// when the current lap began (lap 1 and up)
	float last_lap;						// how long the last whole lap took; 0 before there's one
	// for the hi-res audio
	long forward_speed;					// player_z_speed, opponents_z_speed
	bool accelerating;					// its engine is pushing it on: the accelerator is down (the player's), or
										// the computer's driving isn't braking, nor in the air (the opponent's)
	bool on_chains;						// hanging from the crane, or waiting above the track for the drop start (--crane)
};

struct CameraView
{
	long x, y, z;						// x and z are in drawing units already, y is still fixed point
	long x_angle, y_angle, z_angle;
	bool outside;						// outside view (behind the car) instead of the cockpit
	long target_x, target_y, target_z;	// track menu and preview only: the view looks from the camera
										// to here instead of using the angles (drawing units)
};

// What a person driving a car sees of it: the dashboard, the cockpit, and what their car's sounds
// need. One for each player, not each car
struct DriverView
{
	int car;							// the car they drive: an index into cars[]
	int rival;							// the car they race (rival_distance, rival_behind): an index, or -1
	long speed;							// speed bar value (CalculateDisplaySpeed)
	long damage;						// crack in the roll cage (new_damage)
	long holes;							// holes in the roll cage (nholes)
	long boost_left;					// boostReserve
	long boost_full;					// what the race started with (the track's StandardBoost or SuperBoost)
	long boost_on;						// boost_activated: the flames are showing
	long steering;						// left_right_value: -15 left, 15 right, 0 straight or off the road
	long left_wheel_angle, right_wheel_angle;
	long front_left_below_road, front_right_below_road;	// for the cockpit wheels
	long chains;						// how far down the cockpit the crane's chains reach (CraneChainsBottom)
	long segment;						// track segment the car is on
	long rival_distance;				// as on the dashboard (CalculateOpponentsDistance)
	bool rival_behind;					// the rival is behind
	// for the hi-res audio
	long revs;							// engineRevs: 0 to 4782
	long slide;							// player_x_speed: the car's sideways speed
	bool on_road;						// touching_road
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

enum ViewKind
{
	VIEW_GAME,							// the game's own camera, as it worked it out: the cockpit, its outside
										// view, the track menu and preview
	VIEW_CHASE,							// later: a camera behind the car, placed by the renderer
	VIEW_FREE							// later: a position and angles worked out elsewhere (a camera by the track)
};

// Part of the window, 0 to 1 across and down: the whole window is 0, 0, 1, 1
struct ScreenPart { float x, y, w, h; };

// A picture on part of the window
struct ViewOf
{
	ViewKind kind;
	int car;							// the car it follows: an index into cars[]
	int driver;							// whose cockpit and dashboard it shows: an index into drivers[]
	ScreenPart part;
	CameraView camera;					// VIEW_GAME and VIEW_FREE: where it looks from
	float look_yaw, look_pitch;			// the player's free look, radians (0 today)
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
	float clock;						// seconds of racing so far, not counting pauses (lap times)
};

struct GameState
{
	int car_count;
	CarView cars[MAX_CARS];				// today: the player's and the opponent's (PLAYER_CAR, OPPONENT_CAR)
	int driver_count;
	DriverView drivers[MAX_DRIVERS];	// today: the player
	int view_count;
	ViewOf views[MAX_VIEWS];			// today: the whole window, the game's camera on the player's car
	RaceView race;
};

// The game as it is now
const GameState &CurrentGameState( void );

// The game at its last two physics steps, during a race. The game moves the cars only once every
// few ticks (frameGap, 6 as on the Amiga), so a renderer that draws more often draws between
// these two, at the fraction DrawFrame is given (render/IRenderer.h). Only the moving parts
// (the cars and the cameras following them) are worth drawing between; the rest is the same in both.
struct GameSteps
{
	GameState previous, latest;
	bool known;							// both steps are from this race or menu; if not, draw the game as it is now
	bool cut[MAX_CARS];					// the car (and so a camera following it) jumped between the two steps:
										// a new race, or put back on the track. Draw the latest step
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

// Filled in StuntCarRacer.cpp, whose variables are private to it: the two cars' positions and
// angles, and the game's camera (views[0])
void FillMainState( GameState *state );

#endif	/* _GAME_STATE */
