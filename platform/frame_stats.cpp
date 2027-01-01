#include "dxstdafx.h"

#include <wchar.h>

#include "platform/frame_stats.h"
#include "platform/timing.h"
#include "platform/window.h"

static Uint32 periodStart = 0;
static int pictures = 0, ticks = 0;

// Ticks are counted over the last five seconds. Smooth drawing runs them in twos and threes
// between pictures, so a one-second count is often one tick out (49 or 51) on a steady 50 Hz.
const int TICK_SECONDS = 5;
static int tickCounts[TICK_SECONDS];
static Uint32 tickTimes[TICK_SECONDS];
static int tickSlot = 0;
static wchar_t ratesText[100] = L"Measuring...";
static wchar_t displayText[200] = L"";

static void UpdateDisplayText( void )
{
#ifdef USE_SDL2
	const char *name = PlatformDisplayName();
	wchar_t wideName[100];
	size_t i = 0;
	for (; name && name[i] && i + 1 < sizeof(wideName)/sizeof(wideName[0]); i++)
		wideName[i] = (name[i] > 0) ? name[i] : L'?';	// plain ASCII only
	wideName[i] = 0;
	int hz = static_cast<int>(1000.0 / PlatformRefreshPeriod() + 0.5);
	int interval = PlatformGetSwapInterval();
	const wchar_t *sync = (interval == 0) ? L"off" : (interval < 0) ? L"adaptive" : L"on";
	swprintf( displayText, sizeof(displayText)/sizeof(displayText[0]), L"%ls: %d Hz, vsync %ls",
		i ? wideName : L"Display", hz, sync );
#endif
}

// Recount once a second; called for each picture and each tick
static void Update( void )
{
	Uint32 now = PlatformTicks();
	if (periodStart == 0)
	{
		periodStart = now;
		pictures = ticks = 0;
		UpdateDisplayText();
		return;
	}
	Uint32 elapsed = now - periodStart;
	if (elapsed < 1000)
		return;
	tickCounts[tickSlot] = ticks;
	tickTimes[tickSlot] = elapsed;
	tickSlot = (tickSlot + 1) % TICK_SECONDS;
	int tickSum = 0;
	Uint32 timeSum = 0;
	for (int i = 0; i < TICK_SECONDS; i++)
		tickSum += tickCounts[i], timeSum += tickTimes[i];
	swprintf( ratesText, sizeof(ratesText)/sizeof(ratesText[0]), L"%.1f pictures/s, %.1f ticks/s",
		pictures * 1000.0 / elapsed, tickSum * 1000.0 / timeSum );
	UpdateDisplayText();
	periodStart = now;
	pictures = ticks = 0;
}

void FrameStatsPicture( void )
{
	++pictures;
	Update();
}

void FrameStatsTick( void )
{
	++ticks;
	Update();
}

const wchar_t *FrameStatsRates( void )
{
	return ratesText;
}

const wchar_t *FrameStatsDisplay( void )
{
	return displayText;
}

// From StuntCarRacer.cpp
extern bool bShowStats;

bool FrameStatsOn( void )
{
	return bShowStats;
}
extern int wideScreen;
float GetTextScale();

void FrameStatsDraw( void )
{
	if (!bShowStats)
		return;

	// The picture's area, which can be narrower than the window
	GLint viewport[4];
	glGetIntegerv( GL_VIEWPORT, viewport );
	int width = viewport[2], height = viewport[3];

	// The font and size RenderText uses, opened here so that any renderer can show the stats.
	// Keep the font and the text helper, which builds a glyph texture, until the size changes.
	static TTF_Font *font = NULL;
	static CDXUTTextHelper *helper = NULL;
	static int helperSize = 0;
	float textScale = GetTextScale();
	int size = static_cast<int>(15 * textScale);
	if (size < 1) size = 1;
	if (helper == NULL || helperSize != size)
	{
		delete helper;
		helper = NULL;
		if (font)
			TTF_CloseFont( font );
#ifdef USE_SDL3
		if (!TTF_WasInit() && !TTF_Init())
			return;
#else
		if (!TTF_WasInit() && TTF_Init() == -1)
			return;
#endif
		font = TTF_OpenFont( "DejaVuSans-Bold.ttf", size );
		if (!font)
			return;
		helper = new CDXUTTextHelper( font, 0, size );
		helperSize = size;
	}

	// Pixels, from the top left; the renderer's matrices are put back afterwards
	glMatrixMode( GL_PROJECTION );
	glPushMatrix();
	glLoadIdentity();
	glOrtho( 0, width, height, 0, -1, 1 );
	glMatrixMode( GL_MODELVIEW );
	glPushMatrix();
	glLoadIdentity();

	helper->Begin();
	helper->SetForegroundColor( D3DXCOLOR( 1.0f, 1.0f, 0.0f, 1.0f ) );
	helper->SetInsertionPos( static_cast<int>((2+(wideScreen?10:0)) * textScale), 0 );
	helper->DrawTextLine( ratesText );
	helper->DrawTextLine( displayText );
	helper->End();

	glMatrixMode( GL_PROJECTION );
	glPopMatrix();
	glMatrixMode( GL_MODELVIEW );
	glPopMatrix();
}
