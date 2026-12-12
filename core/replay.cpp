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
//   120 down 1073741906 0 0      tick, key down, SDL key code, modifier keys, repeat
//   131 up 1073741906 0 0
//   300 pad 5                    gamepad driving input from this tick on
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
#include "core/replay.h"

extern GameModeType GameMode;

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
	int type;							// 'd' key down, 'u' key up, 'p' pad, 'e' end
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
static void EndTick( long t )
{
	ReplayHash hash = { 14695981039346656037ULL, dump };

	if (dump)
		fprintf( dump, "%ld", t );
	ReplayVar( &hash, "GameMode", static_cast<int>(GameMode) );
	HashCarState( &hash );
	HashOpponentState( &hash );
	if (dump)
		fprintf( dump, "\n" );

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
		event.type = (e.type == 'd') ? SDL_KEYDOWN : SDL_KEYUP;
		event.key.windowID = REPLAY_WINDOW_ID;
		event.key.state = (e.type == 'd') ? SDL_PRESSED : SDL_RELEASED;
		event.key.repeat = static_cast<Uint8>(e.repeat);
		event.key.keysym.sym = static_cast<SDL_Keycode>(e.code);
		event.key.keysym.mod = static_cast<Uint16>(e.mod);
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

bool ReplayKeepEvent( const SDL_Event &event )
{
	bool key = (event.type == SDL_KEYDOWN) || (event.type == SDL_KEYUP);

	if (ReplayMode == REPLAY_PLAY)
	{
		if (key)
			return event.key.windowID == REPLAY_WINDOW_ID;
		// the real keyboard and gamepads are ignored while a recording plays
		return !((event.type >= SDL_KEYDOWN && event.type <= SDL_KEYMAPCHANGED) ||
				 (event.type >= SDL_JOYAXISMOTION && event.type <= SDL_CONTROLLERSENSORUPDATE));
	}

	if (ReplayMode == REPLAY_RECORD && key && recording)
	{
#ifdef __APPLE__
		if (event.key.keysym.mod & KMOD_GUI)
			return true;			// Cmd shortcuts are not game keys
#endif
		fprintf( recording, "%ld %s %ld %ld %d\n", tick, (event.type == SDL_KEYDOWN) ? "down" : "up",
				 static_cast<long>(event.key.keysym.sym), static_cast<long>(event.key.keysym.mod), event.key.repeat );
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
#endif
