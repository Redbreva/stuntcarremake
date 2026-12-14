#ifndef _PLATFORM_FRAME_STATS_H_
#define _PLATFORM_FRAME_STATS_H_

// Counts what the main loop does, for the stats lines that F5 (or --fps) shows:
// pictures shown per second and game ticks run per second (over five seconds), on the real clock,
// and the screen the window is on. Nothing here affects the game.

void FrameStatsPicture( void );		// a picture has just been shown
void FrameStatsTick( void );		// a game tick has just finished

// Two lines of text, updated once a second
const wchar_t *FrameStatsRates( void );
const wchar_t *FrameStatsDisplay( void );
bool FrameStatsOn( void );			// F5 or --fps: the lines are showing

// Draw the two lines at the top left of the picture, if the stats are on.
// PlatformSwap calls it, so they are on every picture, whatever drew it.
void FrameStatsDraw( void );

#endif
