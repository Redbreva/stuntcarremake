#ifndef _GAMEPAD_H_
#define _GAMEPAD_H_

#ifdef USE_SDL2
#include "dx_linux.h"

// Gamepad support for the SDL2 builds, with the same driving controls as the
// XInput code in CarControl() (Car_Behaviour.cpp), plus the D-pad for turning.

void GamepadInit();

// Pass every SDL event to this. Opens and closes pads, and turns menu buttons
// into the matching key presses.
void GamepadEvent( const SDL_Event &event, GameModeType gameMode, long trackID, bool paused );

// The driving controls held now, as KEY_P1_ flags
DWORD GamepadInput();

// false: don't use the gamepads, for driving or in the menus. Used unless this is called.
void GamepadUse( bool use );

#ifdef USE_SDL3
bool GamepadConnected();

// Which names the gamepad's buttons have. GAMEPAD_XBOX for any other make too, or if there's none.
enum GamepadMake { GAMEPAD_XBOX, GAMEPAD_PS3, GAMEPAD_PS4, GAMEPAD_PS5 };
GamepadMake GamepadButtons();
#endif
#endif

#endif
