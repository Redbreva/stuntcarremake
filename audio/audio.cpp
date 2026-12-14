/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

#include <string.h>
#include <wchar.h>
#include "audio/IAudio.h"

extern IAudio *CreateClassicAudio( void );
#ifdef USE_HIRES_AUDIO
extern IAudio *CreateHiresAudio( void );
#endif

namespace {

// Plays nothing, and says every call worked. Positions are always 0: they only choose where the
// next engine sample starts, never anything in the game.
struct SilentAudio : public IAudio
{
	bool Create( void ) { return true; }
	void Destroy( void ) {}
	bool Load( SoundId, const void *, long ) { return true; }
	void Unload( SoundId ) {}
	bool Play( SoundId, bool ) { return true; }
	bool Stop( SoundId ) { return true; }
	bool SetFrequency( SoundId, long ) { return true; }
	bool SetVolume( SoundId, long ) { return true; }
	bool SetPan( SoundId, long ) { return true; }
	bool SetPosition( SoundId, long ) { return true; }
	bool GetPosition( SoundId, long *position ) { *position = 0; return true; }
};

SilentAudio silent;
IAudio *current = &silent;

}

IAudio *CreateAudio( const char *name )
{
	if (!strcmp( name, "classic" ))
		return CreateClassicAudio();
#ifdef USE_HIRES_AUDIO
	if (!strcmp( name, "hires" ))
		return CreateHiresAudio();
#endif
	if (!strcmp( name, "silent" ))
		return new SilentAudio();
	return NULL;
}

IAudio *GameAudio( void )
{
	return current;
}

void SetGameAudio( IAudio *audio )
{
	current = audio ? audio : &silent;
}

SoundId SoundIdFromName( const wchar_t *name )
{
	static const wchar_t *names[SOUND_COUNT] = { L"TICKOVER", L"ENGINEPITCH2", L"ENGINEPITCH3", L"ENGINEPITCH4", L"ENGINEPITCH5",
		L"ENGINEPITCH6", L"ENGINEPITCH7", L"ENGINEPITCH8", L"GROUNDED", L"SMASH", L"CREAK", L"OFFROAD", L"WRECK", L"HITCAR" };
	for (int i = 0; i < SOUND_COUNT; i++)
		if (!wcscasecmp( names[i], name ))
			return static_cast<SoundId>(i);
	return SOUND_NONE;
}
