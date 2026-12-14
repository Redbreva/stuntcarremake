/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// All the hi-res audio's sounds, made as they play (no recordings): the V8 (audio/engine_synth.h),
// the knocks and crashes, and the sounds that last while something goes on (the tyres skidding,
// scraping along the track's edge, running on the ground off the track, the wind).

#ifndef _SOUND_SYNTH_H_
#define _SOUND_SYNTH_H_

#include <stdint.h>
#include "audio/engine_synth.h"

enum SoundEffect
{
	EFFECT_LANDING,		// the car lands: a thump through the suspension
	EFFECT_SMASH,		// a hole in the frame: a crash of metal
	EFFECT_CREAK,		// the frame takes a knock: metal groaning
	EFFECT_HIT_CAR,		// the cars touch: a bang
	EFFECT_COUNT
};

// What goes on while it plays, each 0 to 1. Changes are eased, so they can be set as rarely as
// the game's frames come.
struct SoundScene
{
	bool engineOn;
	float rpm, throttle;		// the engine (rpm 0 to about 6500)
	float skid;					// the tyres sliding on the road
	float scrape;				// the car scraping along the track's edge
	float offRoad;				// the wheels running on the ground off the track
	float speed;				// the car's speed, for the wind and how the scrapes sound
};

class SoundSynth
{
public:
	explicit SoundSynth( float sampleRate );

	void Trigger( SoundEffect effect, float strength );
	void SetScene( const SoundScene &scene );

	// The next count samples, mono, about -1 to 1, written to out
	void Render( float *out, int count );

private:
	struct Resonator		// a ringing mode: a two-pole filter
	{
		float a1, a2, y1, y2, gain;
		void Set( float hz, float decaySeconds, float rate, float g );
		float Step( float in );
	};
	enum { MODES = 7, VOICES = 12 };
	struct Voice
	{
		SoundEffect effect;
		float age, strength, phase, lp, hp, body, click;
		Resonator modes[MODES];
		int modeCount;
		bool active;
	};

	float rate;
	uint32_t random;
	EngineSynth engine;
	SoundScene target, now;
	float engineLevel;
	float sinceLanding;		// s since the last landing
	Voice voices[VOICES];

	// the lasting sounds' filters
	float skidPhase, skidWobble, skidRough, scrapeLp, offLp1, offLp2, windLp1, windLp2;
	Resonator scrapeModes[3], gravelMode;

	float Noise( void );
	float RenderVoice( Voice &v, float dt );
};

#endif
