#include "dxstdafx.h"

#include "platform/timing.h"

Uint32 PlatformTicks()
{
	return SDL_GetTicks();
}

void PlatformDelay( Uint32 ms )
{
	SDL_Delay( ms );
}

void TickPacer::Start()
{
	next = SDL_GetTicks();
}

void TickPacer::Wait()
{
	next += 1000/50;
	int32_t timetowait = static_cast<int32_t>(next - SDL_GetTicks());
	if (timetowait > 0)
		SDL_Delay(timetowait);
	else if (timetowait < -100)
		next = SDL_GetTicks();	// long stall: carry on from now, don't race to catch up
}
