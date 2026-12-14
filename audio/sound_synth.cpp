/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

#include <math.h>
#include <string.h>
#include "audio/sound_synth.h"

namespace {

const float PI = 3.14159265f;

// How long each knock lasts (s), and the metal's ringing modes for those that have them:
// frequencies (Hz) and how long each rings (s). Uneven spacing, as in bent tube and panels.
const float LENGTH[EFFECT_COUNT] = { 0.5f, 1.2f, 0.6f, 0.45f };
// (short rings, and many of them, so they crunch rather than chime)
const float SMASH_HZ[7] = { 433.0f, 761.0f, 1187.0f, 1733.0f, 2390.0f, 3170.0f, 4410.0f };
const float SMASH_RING[7] = { 0.16f, 0.14f, 0.12f, 0.1f, 0.09f, 0.08f, 0.07f };
const float HIT_HZ[3] = { 517.0f, 1290.0f, 2710.0f };
const float HIT_RING[3] = { 0.07f, 0.06f, 0.05f };
// A landing has no ringing at all: a thud through the tyres and the chassis, and the suspension
// clunking at the bottom of its travel and again as it comes back (s after the landing)
const float CLUNK_AGAIN = 0.075f;
// A landing soon after another (the game repeats its sound while the car stays down hard) is quieter
const float LANDING_REPEAT = 0.25f, LANDING_REPEAT_STRENGTH = 0.3f;
const float CREAK_HZ[3] = { 620.0f, 1310.0f, 2050.0f };
const float CREAK_RING[3] = { 0.08f, 0.06f, 0.05f };

// How loud each knock is, against the engine
const float VOICE_GAIN[EFFECT_COUNT] = { 1.1f, 0.22f, 0.4f, 0.2f };

// How quickly the lasting sounds follow the game (s)
const float EASE_UP = 0.04f, EASE_DOWN = 0.15f;

float Ease( float now, float target, float dt )
{
	float t = target > now ? EASE_UP : EASE_DOWN;
	return now + (target - now) * (1.0f - expf( -dt / t ));
}

}

void SoundSynth::Resonator::Set( float hz, float decaySeconds, float rate, float g )
{
	float r = expf( -1.0f / (decaySeconds * rate) * 6.9f );		// down 60 dB over the decay
	a1 = 2.0f * r * cosf( 2.0f * PI * hz / rate );
	a2 = -r * r;
	y1 = y2 = 0.0f;
	gain = g;
}

float SoundSynth::Resonator::Step( float in )
{
	float y = in + a1 * y1 + a2 * y2;
	y2 = y1;
	y1 = y;
	return y * gain;
}

SoundSynth::SoundSynth( float sampleRate )
	: rate( sampleRate ), random( 12345 ), engine( sampleRate, 7 ), engineLevel( 0.0f ), sinceLanding( 1.0f ),
	  skidPhase( 0 ), skidWobble( 0 ), skidRough( 0 ), scrapeLp( 0 ), offLp1( 0 ), offLp2( 0 ),
	  windLp1( 0 ), windLp2( 0 )
{
	memset( &target, 0, sizeof(target) );
	target.rpm = 850.0f;
	now = target;
	for (int i = 0; i < VOICES; i++)
		voices[i].active = false;
	const float scrapeHz[3] = { 2400.0f, 3700.0f, 5200.0f };
	for (int i = 0; i < 3; i++)
		scrapeModes[i].Set( scrapeHz[i], 0.015f, rate, 0.03f );
	gravelMode.Set( 1500.0f, 0.02f, rate, 0.15f );
}

float SoundSynth::Noise( void )
{
	random = random * 1664525u + 1013904223u;
	return static_cast<float>( random >> 8 ) / 8388608.0f - 1.0f;
}

void SoundSynth::SetScene( const SoundScene &scene )
{
	target = scene;
}

void SoundSynth::Trigger( SoundEffect effect, float strength )
{
	if (effect == EFFECT_LANDING)
	{
		if (sinceLanding < LANDING_REPEAT)
			strength *= LANDING_REPEAT_STRENGTH;
		sinceLanding = 0.0f;
	}
	// a free voice, or else the oldest
	Voice *v = &voices[0];
	for (int i = 0; i < VOICES; i++)
	{
		if (!voices[i].active) { v = &voices[i]; break; }
		if (voices[i].age > v->age) v = &voices[i];
	}
	v->effect = effect;
	v->age = 0.0f;
	v->strength = strength;
	v->phase = 0.0f;
	v->lp = v->hp = v->body = v->click = 0.0f;
	v->active = true;
	v->modeCount = 0;
	// each knock a little different
	float spread = 1.0f + 0.06f * Noise();
	switch (effect)
	{
	case EFFECT_SMASH:
		for (int i = 0; i < 7; i++)
			v->modes[v->modeCount++].Set( SMASH_HZ[i] * spread, SMASH_RING[i], rate, 0.02f );
		break;
	case EFFECT_HIT_CAR:
		for (int i = 0; i < 3; i++)
			v->modes[v->modeCount++].Set( HIT_HZ[i] * spread, HIT_RING[i], rate, 0.05f );
		break;
	case EFFECT_LANDING:
		break;
	case EFFECT_CREAK:
		for (int i = 0; i < 3; i++)
			v->modes[v->modeCount++].Set( CREAK_HZ[i] * spread, CREAK_RING[i], rate, 0.06f );
		break;
	default:
		break;
	}
}

float SoundSynth::RenderVoice( Voice &v, float dt )
{
	float t = v.age, out = 0.0f, excite = 0.0f;
	switch (v.effect)
	{
	case EFFECT_LANDING:
	case EFFECT_HIT_CAR:
	case EFFECT_SMASH:
	{
		// The thud: noise, low-passed twice to a dull rumble with no note in it
		float thudLength = v.effect == EFFECT_HIT_CAR ? 0.05f : 0.09f;
		float attack = t < 0.004f ? t / 0.004f : 1.0f;
		float n = Noise() * attack * expf( -t / thudLength );
		v.lp += (n - v.lp) * 0.012f;
		v.hp += (v.lp - v.hp) * 0.012f;
		out += v.hp * 9.0f;
		// the body: a duller knock, a little higher
		v.body += (n - v.body) * 0.06f;
		out += (v.body - v.hp) * 0.6f * expf( -t / 0.04f );
		// the suspension's clunks: short, and soft-edged
		float clunk = (t < 0.006f ? 1.0f : 0.0f) + (t >= CLUNK_AGAIN && t < CLUNK_AGAIN + 0.005f ? 0.5f : 0.0f);
		v.click += (Noise() * clunk - v.click) * 0.2f;
		out += v.click * (v.effect == EFFECT_LANDING ? 0.5f : 0.3f);
		// metal: a short burst into the modes, and for the smash a crunch of fragments
		excite = Noise() * expf( -t / 0.012f );
		if (v.effect == EFFECT_SMASH)
		{
			float crunch = t < 0.35f ? expf( -t / 0.12f ) : 0.0f;
			if (Noise() > 1.0f - 0.08f * crunch)
				excite += Noise() * 2.0f;
			out += (Noise() * crunch - v.click) * 0.08f;
		}
		break;
	}
	case EFFECT_CREAK:
	{
		// stick and slip: a rough pulse train, its pitch wandering down, through the frame's modes
		float hz = 150.0f + 40.0f * sinf( 2.0f * PI * 6.0f * t ) - 60.0f * t;
		v.phase += hz * dt;
		float env = (t < 0.03f ? t / 0.03f : expf( -(t - 0.03f) / 0.18f ));
		if (v.phase >= 1.0f)
		{
			v.phase -= 1.0f;
			excite = env * (0.7f + 0.3f * Noise());
		}
		excite += Noise() * env * 0.05f;
		break;
	}
	default:
		break;
	}
	for (int m = 0; m < v.modeCount; m++)
		out += v.modes[m].Step( excite );
	v.age += dt;
	if (v.age > LENGTH[v.effect])
		v.active = false;
	return out * v.strength * VOICE_GAIN[v.effect];
}

void SoundSynth::Render( float *out, int count )
{
	const float dt = 1.0f / rate;
	sinceLanding += count * dt;
	memset( out, 0, sizeof(float) * count );

	// the engine: set once a block; it eases on its own
	engine.Set( target.rpm, target.throttle );

	for (int i = 0; i < count; i++)
	{
		now.skid = Ease( now.skid, target.skid, dt );
		now.scrape = Ease( now.scrape, target.scrape, dt );
		now.offRoad = Ease( now.offRoad, target.offRoad, dt );
		now.speed = Ease( now.speed, target.speed, dt );
		engineLevel = Ease( engineLevel, target.engineOn ? 1.0f : 0.0f, dt );

		float mix = 0.0f;

		// the tyres squealing: a wavering tone and its roughness
		if (now.skid > 0.001f)
		{
			skidWobble += (Noise() * 40.0f - skidWobble) * 0.002f;
			skidPhase += (880.0f + 180.0f * now.skid + skidWobble) * dt;
			skidPhase -= floorf( skidPhase );
			skidRough += (Noise() - skidRough) * 0.05f;
			float tone = sinf( 2.0f * PI * skidPhase ) + 0.3f * sinf( 4.0f * PI * skidPhase );
			mix += (tone * (0.6f + 0.8f * skidRough) + Noise() * 0.15f) * now.skid * 0.2f;
		}

		// scraping along the edge: grinding noise, and sparks crackling
		if (now.scrape > 0.001f)
		{
			float n = Noise();
			scrapeLp += (n - scrapeLp) * (0.25f + 0.4f * now.speed);
			float grind = n - scrapeLp;		// the higher part
			float crackle = (Noise() > 0.985f - 0.01f * now.speed) ? Noise() * 3.0f : 0.0f;
			float ring = 0.0f;
			for (int m = 0; m < 3; m++)
				ring += scrapeModes[m].Step( grind * 0.3f + crackle );
			mix += (grind * 0.25f + ring + crackle * 0.05f) * now.scrape * 0.3f;
		}

		// off the track: a low rumble, and gravel
		if (now.offRoad > 0.001f)
		{
			float n = Noise();
			offLp1 += (n - offLp1) * 0.02f;
			offLp2 += (offLp1 - offLp2) * 0.02f;
			float stones = Noise() > 0.97f ? Noise() : 0.0f;
			mix += (offLp2 * 3.0f + gravelMode.Step( stones )) * now.offRoad * 0.3f;
		}

		// the wind, rising with speed
		if (now.speed > 0.01f)
		{
			float n = Noise();
			windLp1 += (n - windLp1) * (0.03f + 0.08f * now.speed);
			windLp2 += (windLp1 - windLp2) * 0.5f;
			mix += (windLp1 - windLp2 * 0.6f) * now.speed * now.speed * 0.25f;
		}

		// the knocks
		for (int v = 0; v < VOICES; v++)
			if (voices[v].active)
				mix += RenderVoice( voices[v], dt );

		out[i] = mix;
	}

	// the engine, faded in and out as it starts and stops
	float engineGain = 0.42f * engineLevel;
	if (engineGain > 0.0005f)
		engine.Render( out, count, engineGain );

	// a gentle limit, so a crash over the engine doesn't clip
	for (int i = 0; i < count; i++)
		out[i] = tanhf( out[i] );
}
