/*
 * SPDX-License-Identifier: LGPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Redbreva
 *
 * Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
 * Public License v3 or later. See LICENSE and THIRD-PARTY.md.
 */

// Writes test runs of the made sounds to WAV files, for listening to and comparing with
// recordings without starting the game:
//   engine_lab <out.wav> [run]
// run: "effects": each knock and lasting sound in turn; "sweep" (default): full throttle from 1500 to 6000 rpm, a gear change, then the throttle
// closed down to tick-over; "idle": tick-over and a few blips; "opponent": the other car comes up from
// behind, sits alongside and pulls away, first on its own and then over the player's engine.

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <vector>
#include "audio/engine_synth.h"
#include "audio/sound_synth.h"

static void WriteWav( const char *path, const std::vector<float> &s, int rate, int channels )
{
	FILE *f = fopen( path, "wb" );
	if (!f) { perror( path ); return; }
	uint32_t data = static_cast<uint32_t>( s.size() * 2 ), riff = 36 + data, fmt = 16, byteRate = rate * 2 * channels;
	uint16_t pcm = 1, channelCount = channels, align = 2 * channels, bits = 16;
	fwrite( "RIFF", 1, 4, f ); fwrite( &riff, 4, 1, f ); fwrite( "WAVEfmt ", 1, 8, f );
	fwrite( &fmt, 4, 1, f ); fwrite( &pcm, 2, 1, f ); fwrite( &channelCount, 2, 1, f );
	uint32_t r = rate; fwrite( &r, 4, 1, f ); fwrite( &byteRate, 4, 1, f ); fwrite( &align, 2, 1, f ); fwrite( &bits, 2, 1, f );
	fwrite( "data", 1, 4, f ); fwrite( &data, 4, 1, f );
	for (size_t i = 0; i < s.size(); i++)
	{
		float v = s[i] * 32767.0f;
		int16_t q = static_cast<int16_t>( v > 32767.0f ? 32767 : (v < -32768.0f ? -32768 : v) );
		fwrite( &q, 2, 1, f );
	}
	fclose( f );
}

int main( int argc, char **argv )
{
	if (argc < 2) { printf( "engine_lab <out.wav> [sweep|idle|effects|opponent]\n" ); return 1; }
	const char *run = argc > 2 ? argv[2] : "sweep";
	const int rate = 44100;
	if (!strcmp( run, "effects" ))
	{
		// each sound on its own, then a drive past the edge, a skid and off the track
		SoundSynth synth( static_cast<float>(rate) );
		std::vector<float> out;
		SoundScene scene = {};
		scene.rpm = 850.0f;
		const int block = 441;
		for (int step = 0; step < 2200; step++)		// 10 ms steps
		{
			float t = step * 0.01f;
			if (step == 50) synth.Trigger( EFFECT_LANDING, 0.5f );
			if (step == 120 || step == 130 || step == 140 || step == 150) synth.Trigger( EFFECT_LANDING, 1.0f );	// held down hard
			if (step == 220) synth.Trigger( EFFECT_CREAK, 0.6f );
			if (step == 320) synth.Trigger( EFFECT_SMASH, 1.0f );
			if (step == 470) synth.Trigger( EFFECT_HIT_CAR, 1.0f );
			// 6 to 9 s: scraping along the edge at speed; 10 to 13 s: a skid; 14 to 17 s: off the track
			scene.scrape = (t > 6.0f && t < 9.0f) ? 1.0f : 0.0f;
			scene.skid = (t > 10.0f && t < 13.0f) ? 0.4f + 0.6f * sinf( (t - 10.0f) * 1.0f ) : 0.0f;
			scene.offRoad = (t > 14.0f && t < 17.0f) ? 1.0f : 0.0f;
			scene.speed = (t > 6.0f && t < 17.0f) ? 0.8f : 0.0f;
			// 18 to 22 s: everything together, with the engine
			if (t > 18.0f)
			{
				scene.engineOn = true; scene.rpm = 4200.0f; scene.throttle = 1.0f; scene.speed = 0.9f;
				scene.scrape = t > 19.0f && t < 20.5f ? 1.0f : 0.0f;
				if (step == 2050) synth.Trigger( EFFECT_LANDING, 1.0f );
				if (step == 2110) synth.Trigger( EFFECT_SMASH, 1.0f );
			}
			synth.SetScene( scene );
			size_t at = out.size();
			out.resize( at + block * 2, 0.0f );
			synth.Render( &out[at], block );
		}
		WriteWav( argv[1], out, rate, 2 );
		printf( "Wrote %s: %.1f s\n", argv[1], out.size() / 2 / static_cast<float>(rate) );
		return 0;
	}
	if (!strcmp( run, "opponent" ))
	{
		SoundSynth synth( static_cast<float>(rate) );
		std::vector<float> out;
		SoundScene scene = {};
		const int block = 441;
		for (int step = 0; step < 4000; step++)		// 10 ms steps: two runs of 20 s
		{
			float t = fmodf( step * 0.01f, 20.0f );
			scene.engineOn = step >= 2000;
			scene.rpm = 3500.0f;
			scene.throttle = 1.0f;
			if (step % 12 == 0)			// as often as the game moves it
			{
				// 200 m behind to alongside in 8 s, there for 4 s, then away
				float apart = t < 8.0f ? 200.0f - 24.6f * t : (t < 12.0f ? 3.2f : 3.2f + 24.6f * (t - 12.0f));
				scene.opponentOn = true;
				scene.opponentDistance = apart;
				// passing on the right the first time, on the left the second: the cars are 3 m apart sideways
				scene.opponentSide = (step < 2000 ? 1.0f : -1.0f) * 3.0f / (apart + 1.0f);
				scene.opponentRpm = (t < 8.0f ? 3900.0f : (t < 12.0f ? 3500.0f : 4100.0f)) * 0.86f;
				scene.opponentThrottle = (t > 8.0f && t < 9.0f) ? 0.12f : 1.0f;
			}
			synth.SetScene( scene );
			size_t at = out.size();
			out.resize( at + block * 2, 0.0f );
			synth.Render( &out[at], block );
		}
		WriteWav( argv[1], out, rate, 2 );
		printf( "Wrote %s: %.1f s\n", argv[1], out.size() / 2 / static_cast<float>(rate) );
		return 0;
	}
	EngineSynth engine( static_cast<float>(rate) );
	std::vector<float> out;
	const int block = 441;		// 10 ms steps, as the game would set it
	float seconds = !strcmp( run, "idle" ) ? 8.0f : 11.0f;
	for (float t = 0.0f; t < seconds; t += 0.01f)
	{
		float rpm, throttle;
		if (!strcmp( run, "idle" ))
		{
			bool blip = fmodf( t, 2.5f ) > 1.5f && fmodf( t, 2.5f ) < 1.8f;
			rpm = blip ? 3500.0f : 850.0f;
			throttle = blip ? 1.0f : 0.05f;
		}
		else if (t < 5.6f)	{ rpm = 1500.0f + (6000.0f - 1500.0f) * (t / 5.6f); throttle = 1.0f; }
		else if (t < 5.9f)	{ rpm = 4300.0f; throttle = 0.0f; }
		else if (t < 8.5f)	{ rpm = 4300.0f + 1500.0f * ((t - 5.9f) / 2.6f); throttle = 1.0f; }
		else				{ rpm = 850.0f; throttle = 0.0f; }
		engine.Set( rpm, throttle );
		size_t at = out.size();
		out.resize( at + block, 0.0f );
		engine.Render( &out[at], block, 0.5f );
	}
	WriteWav( argv[1], out, rate, 1 );
	printf( "Wrote %s: %.1f s\n", argv[1], out.size() / static_cast<float>(rate) );
	return 0;
}
