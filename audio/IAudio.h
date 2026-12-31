/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

#ifndef _IAUDIO_H_
#define _IAUDIO_H_

// What plays the game's sounds. The game drives 14 samples through DirectSound-style calls on
// IDirectSoundBuffer8 objects; on every system but Windows those objects (dx_linux) pass each call
// to the IAudio in use, so the game code doesn't change. "classic" plays them with OpenAL exactly
// as before; "hires" hears them as sounds made as they play (audio/hires_audio.cpp); "silent"
// plays nothing (headless replays).

#include <wchar.h>

// The game's samples, in the order of GetWAVRes (wavefunctions.cpp)
enum SoundId
{
	SOUND_NONE = -1,
	SOUND_ENGINE_1,		// TICKOVER: the engine, slowest of 8 pitches
	SOUND_ENGINE_2, SOUND_ENGINE_3, SOUND_ENGINE_4, SOUND_ENGINE_5, SOUND_ENGINE_6, SOUND_ENGINE_7, SOUND_ENGINE_8,
	SOUND_GROUNDED,		// the car lands
	SOUND_SMASH,		// damage
	SOUND_CREAK,		// a smaller knock
	SOUND_OFFROAD,		// wheels off the track
	SOUND_WRECK,		// the car is wrecked
	SOUND_HITCAR,		// the cars touch
	SOUND_COUNT
};

// Each call returns false when that sound can't be played (not loaded, or no sound device):
// the IDirectSoundBuffer8 call then fails as it did before.
struct IAudio
{
	virtual bool Create( void ) = 0;
	virtual void Destroy( void ) = 0;

	virtual bool Load( SoundId id, const void *pcm, long bytes ) = 0;	// 8-bit unsigned mono, 11025 Hz
	virtual void Unload( SoundId id ) = 0;
	virtual bool Play( SoundId id, bool looping ) = 0;
	virtual bool Stop( SoundId id ) = 0;
	virtual bool SetFrequency( SoundId id, long hz ) = 0;
	virtual bool SetVolume( SoundId id, long millibels ) = 0;	// DirectSound units: 0 is full, -10000 silent
	virtual bool SetPan( SoundId id, long pan ) = 0;			// DirectSound units: -10000 left to 10000 right
	virtual bool SetPosition( SoundId id, long position ) = 0;
	virtual bool GetPosition( SoundId id, long *position ) = 0;

	virtual void SetHeard( bool ) {}	// false: follow the game without a sound (CreateBothAudio)

	virtual ~IAudio() {}
};

// The audio called name ("classic" or "silent"), or NULL if there isn't one
IAudio *CreateAudio( const char *name );

// New sounds, made while playing (not on the web). They share the classic audio's OpenAL device, so
// Create fails unless that is open
IAudio *CreateHiresAudio( void );

// "classic" and "hires" together, with one of them heard, so that the sounds can change during a
// game. HearHiResAudio says which; without both it does nothing. NULL if this build has no "hires".
IAudio *CreateBothAudio( bool hires );
void HearHiResAudio( bool hires );

// The audio the game plays through: a silent one until SetGameAudio is called. Set the classic one
// (or both) before the first sound is loaded, as the hi-res one doesn't keep the samples
IAudio *GameAudio( void );
void SetGameAudio( IAudio *audio );

// The sample with this resource name (L"TICKOVER", L"SMASH"...), or SOUND_NONE
SoundId SoundIdFromName( const wchar_t *name );

#endif
