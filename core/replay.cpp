/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// Replays (see core/replay.h). A recording is a text file:
//   scr-replay 1
//   seed 1733961600
//   rules wreck                  only if --wreck was on
//   rules falls                  only if cars fell faster (bFastFalls)
//   rules crane                  only if --crane was on
//   120 down 1073741906 0 0      tick, key down, SDL key code, modifier keys, repeat
//   131 up 1073741906 0 0
//   300 pad 5                    gamepad driving input from this tick on
//   420 menu 4                   the gamepad in a menu: a MenuActionType (menu.h)
//   8603 end                     the game quit during this tick
// A tick is one call of process_events(), so one 50Hz game tick.

#include "dxstdafx.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <vector>
#ifndef _WIN32
#include <unistd.h>
#endif

#include "StuntCarRacer.h"
#include "menu.h"
#include "core/replay.h"
#include "core/GameState.h"

extern GameModeType GameMode;
extern bool bWreckEndsRace, bFastFalls, bCrane;
static bool wreckRule = false, fallsRule = false, craneRule = false;	// in the recording being played

ReplayModeType ReplayMode = REPLAY_OFF;

static long tick = 0;					// ticks started so far
static FILE *recording = NULL;			// being written
static FILE *checksums = NULL, *dump = NULL;
static std::vector<unsigned long long> expected;
static bool expecting = false;
static unsigned long long runChecksum = 14695981039346656037ULL;
static long firstDifference = 0;

struct ReplayEvent
{
	long tick;
	int type;							// 'd' key down, 'u' key up, 'p' pad, 'm' menu, 'e' end
	long code, mod, repeat;
};
static std::vector<ReplayEvent> events;	// being played
static size_t nextEvent = 0;
static long endTick = -1;
static unsigned long padInput = 0;		// last gamepad input recorded or played

// The folder the game was started from. The game then changes to its own folder,
// so file names given on the command line are taken relative to this one.
static char startFolder[1024] = "";

void ReplayRememberFolder( void )
{
#ifndef _WIN32
	if (!getcwd( startFolder, sizeof(startFolder) ))
		startFolder[0] = '\0';
#endif
}

static FILE *OpenFile( const char *file, const char *mode )
{
	char path[2048];

	if (file[0] == '/' || !startFolder[0])
		return fopen( file, mode );
	snprintf( path, sizeof(path), "%s/%s", startFolder, file );
	return fopen( path, mode );
}

// Random numbers for recording and playback, the same on every computer (xorshift64*)
static unsigned long long randomState = 1;

extern "C" int stunt_rand( void )
{
	if (ReplayMode == REPLAY_OFF)
		return rand();

	randomState ^= randomState >> 12;
	randomState ^= randomState << 25;
	randomState ^= randomState >> 27;
	return static_cast<int>(((randomState * 2685821657736338717ULL) >> 33) & 0x7fffffff);
}

static void SetSeed( unsigned long seed )
{
	randomState = seed ? seed : 1;
}

double ReplayTime( void )
{
	return tick * 0.02;
}

bool ReplayRecord( const char *file )
{
	recording = OpenFile( file, "w" );
	if (!recording)
	{
		printf( "Can't write the recording %s\n", file );
		return false;
	}
	unsigned long seed = static_cast<unsigned long>(time( NULL ));
	fprintf( recording, "scr-replay 1\nseed %lu\n", seed );
	SetSeed( seed );
	ReplayMode = REPLAY_RECORD;
	return true;
}

bool ReplayPlay( const char *file )
{
	FILE *in = OpenFile( file, "r" );
	char line[200], word[20];
	unsigned long seed = 0;
	int version = 0;

	if (!in)
	{
		printf( "Can't read the recording %s\n", file );
		return false;
	}
	while (fgets( line, sizeof(line), in ))
	{
		ReplayEvent e = { 0, 0, 0, 0, 0 };
		if (sscanf( line, "scr-replay %d", &version ) == 1 || sscanf( line, "seed %lu", &seed ) == 1)
			continue;
		if (!strncmp( line, "rules wreck", 11 ))
			wreckRule = true;
		if (!strncmp( line, "rules falls", 11 ))
			fallsRule = true;
		if (!strncmp( line, "rules crane", 11 ))
			craneRule = true;
		if (sscanf( line, "%ld %19s %ld %ld %ld", &e.tick, word, &e.code, &e.mod, &e.repeat ) < 2)
			continue;
		e.type = word[0];
		if (e.type == 'e')
			endTick = e.tick;
		else
			events.push_back( e );
	}
	fclose( in );
	if (version != 1)
	{
		printf( "%s is not a recording this version can play\n", file );
		return false;
	}
	if (endTick < 0)
	{
		// the game didn't quit normally while recording: stop after the last event
		endTick = (events.empty() ? 0 : events.back().tick) + 1;
		printf( "Replay: %s has no end, stopping at tick %ld\n", file, endTick );
	}
	SetSeed( seed );
	ReplayMode = REPLAY_PLAY;
	return true;
}

bool ReplayChecksums( const char *file )
{
	checksums = OpenFile( file, "w" );
	if (!checksums)
		printf( "Can't write %s\n", file );
	return checksums != NULL;
}

bool ReplayExpect( const char *file )
{
	FILE *in = OpenFile( file, "r" );
	long t;
	unsigned long long value;

	if (!in)
	{
		printf( "Can't read %s\n", file );
		return false;
	}
	while (fscanf( in, "%ld %llx", &t, &value ) == 2)
	{
		if (t >= static_cast<long>(expected.size()))
			expected.resize( t + 1, 0 );
		expected[t] = value;
	}
	fclose( in );
	expecting = true;
	return true;
}

bool ReplayDump( const char *file )
{
	dump = OpenFile( file, "w" );
	if (!dump)
		printf( "Can't write %s\n", file );
	return dump != NULL;
}

void ReplayValue( ReplayHash *hash, const char *name, long long value )
{
	// FNV-1a over the value's 8 bytes, lowest first
	for (int i = 0; i < 8; i++)
	{
		hash->value ^= static_cast<unsigned long long>(value >> (8 * i)) & 0xff;
		hash->value *= 1099511628211ULL;
	}
	if (hash->dump)
		fprintf( hash->dump, " %s=%lld", name, value );
}

// The state at the end of a tick
// The player's angles back in the game's units, for the dump: AngleRadians turned round, exactly
static long GameAngle( float radians )
{
	return lround( static_cast<double>(radians) * 65536.0 / (2.0 * static_cast<double>(3.14159265358979f)) );
}

// The GameState view, written after the checksummed variables so it can be checked against them
// (in the same words as before the lists of cars, drivers and views)
static void DumpGameState( FILE *out )
{
	const GameState &s = CurrentGameState();
	const CarView &player = s.cars[PLAYER_CAR], &opponent = s.cars[OPPONENT_CAR];
	const DriverView &driver = s.drivers[0];
	const CameraView &camera = s.views[0].camera;
	fprintf( out, " gs.player.x=%ld gs.player.y=%ld gs.player.z=%ld gs.player.x_angle=%ld gs.player.y_angle=%ld gs.player.z_angle=%ld",
			 player.x, player.y, player.z, GameAngle( player.x_angle ), GameAngle( player.y_angle ), GameAngle( player.z_angle ) );
	fprintf( out, " gs.player.speed=%ld gs.player.damage=%ld gs.player.holes=%ld gs.player.boost_left=%ld gs.player.boost_on=%ld",
			 driver.speed, driver.damage, driver.holes, driver.boost_left, driver.boost_on );
	fprintf( out, " gs.player.left_wheel_angle=%ld gs.player.right_wheel_angle=%ld gs.player.front_left_below_road=%ld gs.player.front_right_below_road=%ld",
			 driver.left_wheel_angle, driver.right_wheel_angle, driver.front_left_below_road, driver.front_right_below_road );
	fprintf( out, " gs.player.piece=%ld gs.player.segment=%ld gs.player.lap=%ld",
			 player.piece, driver.segment, player.lap );
	fprintf( out, " gs.opponent.x=%ld gs.opponent.y=%ld gs.opponent.z=%ld gs.opponent.x_angle=%a gs.opponent.y_angle=%a gs.opponent.z_angle=%a",
			 opponent.x, opponent.y, opponent.z, opponent.x_angle, opponent.y_angle, opponent.z_angle );
	fprintf( out, " gs.opponent.id=%ld gs.opponent.piece=%ld gs.opponent.distance=%ld gs.opponent.behind=%d",
			 opponent.id, opponent.piece, driver.rival_distance, driver.rival_behind ? 1 : 0 );
	fprintf( out, " gs.camera.x=%ld gs.camera.y=%ld gs.camera.z=%ld gs.camera.x_angle=%ld gs.camera.y_angle=%ld gs.camera.z_angle=%ld gs.camera.outside=%d",
			 camera.x, camera.y, camera.z, camera.x_angle, camera.y_angle, camera.z_angle, camera.outside ? 1 : 0 );
	fprintf( out, " gs.race.mode=%d gs.race.track=%ld gs.race.super_league=%d gs.race.finished=%d gs.race.won=%d gs.race.paused=%d gs.race.track_draw_mode=%ld",
			 s.race.mode, s.race.track, s.race.super_league ? 1 : 0, s.race.finished ? 1 : 0, s.race.won ? 1 : 0, s.race.paused ? 1 : 0, s.race.track_draw_mode );
	long count = 0;
	TrackPieces( &count );
	fprintf( out, " gs.track.pieces=%ld", count );
}

static void EndTick( long t )
{
	ReplayHash hash = { 14695981039346656037ULL, dump };

	if (dump)
		fprintf( dump, "%ld", t );
	ReplayVar( &hash, "GameMode", static_cast<int>(GameMode) );
	HashCarState( &hash );
	HashOpponentState( &hash );
	if (dump)
	{
		DumpGameState( dump );	// not part of the checksum
		fprintf( dump, "\n" );
	}

	if (checksums)
		fprintf( checksums, "%ld %016llx\n", t, hash.value );

	runChecksum ^= hash.value;
	runChecksum *= 1099511628211ULL;

	if (expecting && !firstDifference)
	{
		unsigned long long want = (t < static_cast<long>(expected.size())) ? expected[t] : 0;
		if (want != hash.value)
		{
			firstDifference = t;
			printf( "Replay: differs at tick %ld (expected %016llx, got %016llx)\n", t, want, hash.value );
			ReplayFinish();
			exit( 1 );
		}
	}
}

void ReplayFinish( void )
{
	static bool finished = false;

	if (ReplayMode == REPLAY_OFF || finished)
		return;
	finished = true;

	if (recording)
	{
		fprintf( recording, "%ld end\n", tick );
		fclose( recording );
		recording = NULL;
	}
	if (checksums)
		fclose( checksums );
	if (dump)
		fclose( dump );
	printf( "Replay: %ld ticks, checksum %016llx\n", tick - 1, runChecksum );
	if (expecting && !firstDifference)
	{
		long want = static_cast<long>(expected.size()) - 1;
		if (want != tick - 1)
		{
			printf( "Replay: expected %ld ticks\n", want );
			exit( 1 );
		}
		printf( "Replay: matches the expected checksums\n" );
	}
}

#ifdef USE_SDL2
#define REPLAY_WINDOW_ID	(0x5352)	// marks key events that come from a recording

void ReplayStartTick( void )
{
	if (tick == 0 && ReplayMode == REPLAY_RECORD && bWreckEndsRace)
		fprintf( recording, "rules wreck\n" );
	if (tick == 0 && ReplayMode == REPLAY_RECORD && bFastFalls)
		fprintf( recording, "rules falls\n" );
	if (tick == 0 && ReplayMode == REPLAY_RECORD && bCrane)
		fprintf( recording, "rules crane\n" );
	if (tick == 0 && ReplayMode == REPLAY_PLAY)
	{
		bWreckEndsRace = wreckRule;		// the recording's rules, not the command line's
		bFastFalls = fallsRule;
		bCrane = craneRule;
	}

	if (ReplayMode == REPLAY_OFF)
		return;

	if (tick > 0)
		EndTick( tick );
	tick++;

	if (ReplayMode != REPLAY_PLAY)
		return;

	for (; nextEvent < events.size() && events[nextEvent].tick <= tick; nextEvent++)
	{
		const ReplayEvent &e = events[nextEvent];
		if (e.type == 'p')
		{
			padInput = e.code;
			continue;
		}
		SDL_Event event;
		memset( &event, 0, sizeof(event) );
		if (e.type == 'm')
		{
			event.type = SDL_USEREVENT;		// in its place among the keys: see ReplayKeepEvent
			event.user.windowID = REPLAY_WINDOW_ID;
			event.user.code = static_cast<Sint32>(e.code);
			SDL_PushEvent( &event );
			continue;
		}
		event.type = (e.type == 'd') ? SDL_KEYDOWN : SDL_KEYUP;
		event.key.windowID = REPLAY_WINDOW_ID;
#ifdef USE_SDL3
		event.key.down = (e.type == 'd');
		event.key.repeat = (e.repeat != 0);
		event.key.key = static_cast<SDL_Keycode>(e.code);
		event.key.mod = static_cast<SDL_Keymod>(e.mod);
#else
		event.key.state = (e.type == 'd') ? SDL_PRESSED : SDL_RELEASED;
		event.key.repeat = static_cast<Uint8>(e.repeat);
		event.key.keysym.sym = static_cast<SDL_Keycode>(e.code);
		event.key.keysym.mod = static_cast<Uint16>(e.mod);
#endif
		SDL_PushEvent( &event );
	}
	if (tick == endTick)
	{
		SDL_Event event;
		memset( &event, 0, sizeof(event) );
		event.type = SDL_QUIT;
		SDL_PushEvent( &event );
	}
}

// The key of a key event, and the modifier keys held
#ifdef USE_SDL3
static SDL_Keycode KeyCode( const SDL_Event &event ) { return event.key.key; }
static Uint16 KeyMod( const SDL_Event &event ) { return event.key.mod; }
#else
static SDL_Keycode KeyCode( const SDL_Event &event ) { return event.key.keysym.sym; }
static Uint16 KeyMod( const SDL_Event &event ) { return event.key.keysym.mod; }
#endif

bool ReplayKeepEvent( const SDL_Event &event )
{
	bool key = (event.type == SDL_KEYDOWN) || (event.type == SDL_KEYUP);

	if (ReplayMode == REPLAY_PLAY)
	{
		if (key)
			return event.key.windowID == REPLAY_WINDOW_ID;
		if (event.type == SDL_USEREVENT && event.user.windowID == REPLAY_WINDOW_ID)
		{
			MenuAction( static_cast<MenuActionType>(event.user.code) );
			return false;
		}
		// the real keyboard and gamepads are ignored while a recording plays
#ifdef USE_SDL3
		return !((event.type >= SDL_EVENT_KEY_DOWN && event.type <= SDL_EVENT_TEXT_EDITING_CANDIDATES) ||
				 (event.type >= SDL_EVENT_JOYSTICK_AXIS_MOTION && event.type <= SDL_EVENT_GAMEPAD_STEAM_HANDLE_UPDATED));
#else
		return !((event.type >= SDL_KEYDOWN && event.type <= SDL_KEYMAPCHANGED) ||
				 (event.type >= SDL_JOYAXISMOTION && event.type <= SDL_CONTROLLERSENSORUPDATE));
#endif
	}

	if (ReplayMode == REPLAY_RECORD && key && recording)
	{
#ifdef __APPLE__
		if (KeyMod( event ) & KMOD_GUI)
			return true;			// Cmd shortcuts are not game keys
#endif
		fprintf( recording, "%ld %s %ld %ld %d\n", tick, (event.type == SDL_KEYDOWN) ? "down" : "up",
				 static_cast<long>(KeyCode( event )), static_cast<long>(KeyMod( event )), event.key.repeat ? 1 : 0 );
	}
	return true;
}

unsigned long ReplayGamepad( unsigned long live )
{
	if (ReplayMode == REPLAY_PLAY)
		return padInput;

	if (ReplayMode == REPLAY_RECORD && recording && live != padInput)
	{
		fprintf( recording, "%ld pad %lu\n", tick, live );
		padInput = live;
	}
	return live;
}

void ReplayMenu( int action )
{
	if (ReplayMode == REPLAY_RECORD && recording)
		fprintf( recording, "%ld menu %d\n", tick, action );
}
#endif
