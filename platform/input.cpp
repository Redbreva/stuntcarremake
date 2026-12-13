#include "dxstdafx.h"

#include "StuntCarRacer.h"
#include "Car_Behaviour.h"
#include "Track.h"
#include "platform/input.h"
#include "platform/window.h"
#include "platform/gamepad.h"
#include "core/replay.h"

// Game variables the gamepad and the window need
extern GameModeType GameMode;
extern long TrackID;
extern bool bPaused;
extern int wideScreen;

bool process_events()
{
	SDL_Event event;
#ifdef USE_SDL2
	ReplayStartTick();
#endif
	while( SDL_PollEvent( &event ) ) {
#ifdef USE_SDL2
		if( !ReplayKeepEvent( event ) ) continue;
		GamepadEvent( event, GameMode, TrackID, bPaused );
#endif
		switch( event.type ) {
		case SDL_KEYDOWN:
		{
#ifdef __APPLE__
			// Cmd+key is a shortcut, never a game key
			if( event.key.keysym.mod & KMOD_GUI ) {
				if( event.key.keysym.sym == SDLK_RETURN && !event.key.repeat )
					PlatformToggleFullscreen();
				break;
			}
#endif
			UINT key = event.key.keysym.sym;
			// some special cases for French keyboards
			if((event.key.keysym.mod & KMOD_SHIFT) == 0)
			switch(event.key.keysym.sym) {
				case SDLK_AMPERSAND:	key = SDLK_1; break;
				case 233:				key = SDLK_2; break;
				case SDLK_QUOTEDBL:		key = SDLK_3; break;
				case SDLK_QUOTE:		key = SDLK_4; break;
				case SDLK_LEFTPAREN:	key = SDLK_5; break;
				case SDLK_MINUS:		key = SDLK_6; break;
				case 232:				key = SDLK_7; break;
				case SDLK_UNDERSCORE:	key = SDLK_8; break;
				case 231:				key = SDLK_9; break;
				case 224:				key = SDLK_0; break;
			}
#ifdef USE_SDL2
			bool repeat = event.key.repeat != 0;
#else
			bool repeat = false;	// SDL 1.2 doesn't say
#endif
			if( !GameKeyDown( key, repeat ) )
				return false;
			break;
		}
		case SDL_KEYUP:
			GameKeyUp( event.key.keysym.sym );
			break;
#ifdef USE_SDL2
		case SDL_WINDOWEVENT:
			if( event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
				event.window.event == SDL_WINDOWEVENT_RESIZED )
			{
				int width = event.window.data1;
				int height = event.window.data2;
				PlatformKeepAspect( &width, &height, wideScreen != 0 );
				int drawable_width, drawable_height;
				PlatformDrawableSize( &drawable_width, &drawable_height );
				GameWindowResized( drawable_width, drawable_height );
			}
			break;
#endif
		case SDL_QUIT:
			return false;
		}
	}
	return true;
}
