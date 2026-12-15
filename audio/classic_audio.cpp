/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// The game's sound as it has always been on Linux and the Mac: OpenAL, through sound_openal.cpp,
// making the same calls dx_linux's IDirectSoundBuffer8 made before IAudio.

#include <stddef.h>
#include "audio/IAudio.h"

typedef struct sound_source_t sound_source_t;
typedef struct sound_buffer_t sound_buffer_t;
bool sound_init( void );
void sound_destroy( void );
sound_buffer_t * sound_load( void* data, int size, int bits, int sign, int channels, int freq );
sound_source_t * sound_source( sound_buffer_t * buffer );
void sound_play( sound_source_t * s );
void sound_play_looping( sound_source_t * s );
void sound_stop( sound_source_t * s );
void sound_release_source( sound_source_t * s );
void sound_release_buffer( sound_buffer_t * s );
void sound_set_frequency( sound_source_t * source, long frequency );
void sound_volume( sound_source_t * s, long decibels );
void sound_pan( sound_source_t * s, long pan );
void sound_set_position( sound_source_t * s, long newpos );
long sound_get_position( sound_source_t * s );

namespace {

const long SILENT = -10000;		// DirectSound's lowest volume

struct ClassicAudio : public IAudio
{
	sound_buffer_t *buffers[SOUND_COUNT];
	sound_source_t *sources[SOUND_COUNT];
	long volumes[SOUND_COUNT];		// as the game set them
	bool heard;

	ClassicAudio() : heard( true )
	{
		for (int i = 0; i < SOUND_COUNT; i++)
			buffers[i] = NULL, sources[i] = NULL, volumes[i] = 0;
	}

	static bool Valid( SoundId id ) { return id > SOUND_NONE && id < SOUND_COUNT; }
	sound_source_t *Source( SoundId id ) { return Valid( id ) ? sources[id] : NULL; }

	bool Create( void ) { return sound_init(); }
	void Destroy( void ) { sound_destroy(); }

	bool Load( SoundId id, const void *pcm, long bytes )
	{
		if (!Valid( id ))
			return false;
		Unload( id );
		buffers[id] = sound_load( const_cast<void *>(pcm), static_cast<int>(bytes), 8, 0, 1, 11025 );
		sources[id] = sound_source( buffers[id] );
		volumes[id] = 0;
		if (!heard && sources[id])
			sound_volume( sources[id], SILENT );
		return true;
	}

	void Unload( SoundId id )
	{
		if (!Valid( id ))
			return;
		if (sources[id])
			sound_release_source( sources[id] ), sources[id] = NULL;
		if (buffers[id])
			sound_release_buffer( buffers[id] ), buffers[id] = NULL;
	}

	bool Play( SoundId id, bool looping )
	{
		sound_source_t *s = Source( id );
		if (!s)
			return false;
		if (looping)
			sound_play_looping( s );
		else
			sound_play( s );
		return true;
	}

	bool Stop( SoundId id )
	{
		sound_source_t *s = Source( id );
		if (!s)
			return false;
		sound_stop( s );
		return true;
	}

	bool SetFrequency( SoundId id, long hz )
	{
		sound_source_t *s = Source( id );
		if (!s)
			return false;
		sound_set_frequency( s, hz );
		return true;
	}

	bool SetVolume( SoundId id, long millibels )
	{
		sound_source_t *s = Source( id );
		if (!s)
			return false;
		volumes[id] = millibels;
		sound_volume( s, heard ? millibels : SILENT );
		return true;
	}

	// Not heard, everything plays on at no volume
	void SetHeard( bool hear )
	{
		heard = hear;
		for (int i = 0; i < SOUND_COUNT; i++)
			if (sources[i])
				sound_volume( sources[i], heard ? volumes[i] : SILENT );
	}

	bool SetPan( SoundId id, long pan )
	{
		sound_source_t *s = Source( id );
		if (!s)
			return false;
		sound_pan( s, pan );
		return true;
	}

	bool SetPosition( SoundId id, long position )
	{
		sound_source_t *s = Source( id );
		if (!s)
			return false;
		sound_set_position( s, position );
		return true;
	}

	bool GetPosition( SoundId id, long *position )
	{
		sound_source_t *s = Source( id );
		if (!s)
			return false;
		*position = sound_get_position( s );
		return true;
	}
};

}

IAudio *CreateClassicAudio( void )
{
	return new ClassicAudio();
}
