/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// Replays: record the keys of a game, play them back exactly, and print a checksum of
// the game state on every tick. Used to prove that a change doesn't alter the game.
// Recording and playback use their own random numbers and a clock of 20 ms per tick,
// so that a replay gives the same result on every computer.

#ifndef _REPLAY
#define _REPLAY

#include <stdio.h>
#include <stddef.h>

enum ReplayModeType { REPLAY_OFF, REPLAY_RECORD, REPLAY_PLAY };
extern ReplayModeType ReplayMode;

// rand() for the core files (see core/*_unit.cpp): the C library's rand() in normal play
extern "C" int stunt_rand( void );

void ReplayRememberFolder( void );			// call before the game changes folder: file names are relative to it
bool ReplayRecord( const char *file );
bool ReplayPlay( const char *file );
bool ReplayChecksums( const char *file );	// write "tick checksum" lines
bool ReplayExpect( const char *file );		// compare with a checksums file; exit(1) at the first difference
bool ReplayDump( const char *file );		// write every variable by name, on every tick
void ReplayFinish( void );

double ReplayTime( void );					// game time: 20 ms per tick

// Collects the game state into a checksum, and optionally a readable dump
struct ReplayHash
{
	unsigned long long value;
	FILE *dump;
};
void ReplayValue( ReplayHash *hash, const char *name, long long value );

template <class T> void ReplayVar( ReplayHash *hash, const char *name, const T &value )
{
	ReplayValue( hash, name, static_cast<long long>(value) );
}

template <class T, size_t N> void ReplayVar( ReplayHash *hash, const char *name, const T (&values)[N] )
{
	for (size_t i = 0; i < N; i++)
		ReplayValue( hash, name, static_cast<long long>(values[i]) );
}

#define REPLAY_VAR(hash, v) ReplayVar( hash, #v, v )

// In core/car_behaviour_unit.cpp and core/opponent_behaviour_unit.cpp
void HashCarState( ReplayHash *hash );
void HashOpponentState( ReplayHash *hash );

#ifdef USE_SDL2
#ifdef USE_SDL3
#include "dx_linux.h"	// includes SDL 3 the way the game needs it
#else
#include <SDL.h>
#endif
// Called by process_events() before it reads events. Ends the last tick and starts the next.
void ReplayStartTick( void );
// Called for each event. false: ignore it (keys from the keyboard while a replay plays).
bool ReplayKeepEvent( const SDL_Event &event );
// The gamepad's driving input for this tick: recorded, or taken from the recording
unsigned long ReplayGamepad( unsigned long live );
// The gamepad did this in a menu: records it
void ReplayMenu( int action );
#endif

#endif	/* _REPLAY */
