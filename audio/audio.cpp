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

#ifdef USE_HIRES_AUDIO
// Both get every call, so the one not heard is always ready. They share OpenAL's device and
// context (sound_init opens them once, and the first Destroy closes them).
struct BothAudio : public IAudio
{
	IAudio *classic, *hires;
	bool hiresHeard;

	BothAudio( bool hear ) : classic( CreateClassicAudio() ), hires( CreateHiresAudio() ) { Hear( hear ); }
	~BothAudio() { delete classic; delete hires; }

	void Hear( bool hear )
	{
		hiresHeard = hear;
		classic->SetHeard( !hear );
		hires->SetHeard( hear );
	}
	bool Result( bool c, bool h ) { return hiresHeard ? h : c; }

	bool Create( void ) { bool h = hires->Create(), c = classic->Create(); return Result( c, h ); }
	void Destroy( void ) { hires->Destroy(); classic->Destroy(); }		// hires first: its thread uses the context
	bool Load( SoundId id, const void *pcm, long bytes ) { bool c = classic->Load( id, pcm, bytes ), h = hires->Load( id, pcm, bytes ); return Result( c, h ); }
	void Unload( SoundId id ) { classic->Unload( id ); hires->Unload( id ); }
	bool Play( SoundId id, bool looping ) { bool c = classic->Play( id, looping ), h = hires->Play( id, looping ); return Result( c, h ); }
	bool Stop( SoundId id ) { bool c = classic->Stop( id ), h = hires->Stop( id ); return Result( c, h ); }
	bool SetFrequency( SoundId id, long hz ) { bool c = classic->SetFrequency( id, hz ), h = hires->SetFrequency( id, hz ); return Result( c, h ); }
	bool SetVolume( SoundId id, long millibels ) { bool c = classic->SetVolume( id, millibels ), h = hires->SetVolume( id, millibels ); return Result( c, h ); }
	bool SetPan( SoundId id, long pan ) { bool c = classic->SetPan( id, pan ), h = hires->SetPan( id, pan ); return Result( c, h ); }
	bool SetPosition( SoundId id, long position ) { bool c = classic->SetPosition( id, position ), h = hires->SetPosition( id, position ); return Result( c, h ); }
	bool GetPosition( SoundId id, long *position ) { return classic->GetPosition( id, position ) || hires->GetPosition( id, position ); }	// hires has none of its own
};

BothAudio *both = NULL;
#endif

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

IAudio *CreateBothAudio( bool hires )
{
#ifdef USE_HIRES_AUDIO
	both = new BothAudio( hires );
	return both;
#else
	return NULL;
#endif
}

void HearHiResAudio( bool hires )
{
#ifdef USE_HIRES_AUDIO
	if (both)
		both->Hear( hires );
#endif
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
