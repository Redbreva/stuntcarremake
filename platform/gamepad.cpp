#ifdef USE_SDL2
#include "dxstdafx.h"

#include "StuntCarRacer.h"
#include "Car_Behaviour.h"
#include "Track.h"
#include "platform/gamepad.h"
#include "core/replay.h"

// XInput's suggested dead zones, scaled to SDL's axis range
#define STICK_DEADZONE		(7849)
#define TRIGGER_THRESHOLD	(30*128)

static SDL_GameController *pad = NULL;
static bool usePad = true;

void GamepadInit()
{
	// Pads already connected are reported by SDL_CONTROLLERDEVICEADDED events
#ifdef USE_SDL3
	if( !SDL_InitSubSystem( SDL_INIT_GAMEPAD ) )
#else
	if( SDL_InitSubSystem( SDL_INIT_GAMECONTROLLER ) != 0 )
#endif
		printf( "No gamepad support: %s\n", SDL_GetError() );
}

// SDL 2 opens a pad by its index, SDL 3 by its id
static void OpenPad( int which )
{
	pad = SDL_GameControllerOpen( which );
	if( pad )
		printf( "Gamepad: %s\n", SDL_GameControllerName( pad ) );
}

static void PressKey( SDL_Keycode key )
{
	SDL_Event event;
	memset( &event, 0, sizeof(event) );
	event.type = SDL_KEYDOWN;
#ifdef USE_SDL3
	event.key.down = true;
	event.key.key = key;
#else
	event.key.state = SDL_PRESSED;
	event.key.keysym.sym = key;
#endif
	SDL_PushEvent( &event );
}

void GamepadUse( bool use )
{
	usePad = use;
}

#ifdef USE_SDL3
bool GamepadConnected()
{
	return pad != NULL;
}

GamepadMake GamepadButtons()
{
	switch( pad ? SDL_GetGamepadType( pad ) : SDL_GAMEPAD_TYPE_UNKNOWN )
	{
	case SDL_GAMEPAD_TYPE_PS3:	return GAMEPAD_PS3;
	case SDL_GAMEPAD_TYPE_PS4:	return GAMEPAD_PS4;
	case SDL_GAMEPAD_TYPE_PS5:	return GAMEPAD_PS5;
	default:					return GAMEPAD_XBOX;
	}
}
#endif

static void MenuButton( int button, GameModeType gameMode, long trackID, bool paused )
{
	if( !usePad )
		return;
	switch( button )
	{
	case SDL_CONTROLLER_BUTTON_A:
		// select track, start game, or leave a finished game (boost while driving)
		if( gameMode == TRACK_MENU || gameMode == TRACK_PREVIEW )
			PressKey( SDLK_s );
		else if( gameMode == GAME_OVER )
			PressKey( SDLK_m );
		break;

	case SDL_CONTROLLER_BUTTON_DPAD_UP:
	case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
		if( gameMode == TRACK_MENU )
			PressKey( SDLK_1 + (trackID + NUM_TRACKS - 1) % NUM_TRACKS );
		break;

	case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
	case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
		if( gameMode == TRACK_MENU )
			PressKey( SDLK_1 + (trackID + 1) % NUM_TRACKS );
		break;

	case SDL_CONTROLLER_BUTTON_START:
		if( gameMode == GAME_IN_PROGRESS )
			PressKey( paused ? SDLK_o : SDLK_p );
		break;

	case SDL_CONTROLLER_BUTTON_Y:	// Triangle
		if( gameMode == GAME_IN_PROGRESS && !paused )
			PressKey( SDLK_r );		// point the car in the opposite direction
		break;

	case SDL_CONTROLLER_BUTTON_BACK:
		PressKey( SDLK_m );
		break;
	}
}

void GamepadEvent( const SDL_Event &event, GameModeType gameMode, long trackID, bool paused )
{
	switch( event.type )
	{
#ifdef USE_SDL3
	case SDL_EVENT_GAMEPAD_ADDED:
		if( !pad )
			OpenPad( event.gdevice.which );
		break;

	case SDL_EVENT_GAMEPAD_REMOVED:
		if( pad && event.gdevice.which == SDL_GetGamepadID( pad ) )
		{
			SDL_CloseGamepad( pad );
			pad = NULL;
			// use another pad if there is one
			int count = 0;
			SDL_JoystickID *pads = SDL_GetGamepads( &count );
			for( int i = 0; i < count && !pad; i++ )
				OpenPad( pads[i] );
			SDL_free( pads );
		}
		break;

	case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
		MenuButton( event.gbutton.button, gameMode, trackID, paused );
		break;
#else
	case SDL_CONTROLLERDEVICEADDED:
		if( !pad )
			OpenPad( event.cdevice.which );
		break;

	case SDL_CONTROLLERDEVICEREMOVED:
		if( pad && event.cdevice.which == SDL_JoystickInstanceID( SDL_GameControllerGetJoystick( pad ) ) )
		{
			SDL_GameControllerClose( pad );
			pad = NULL;
			// use another pad if there is one
			for( int i = 0; i < SDL_NumJoysticks() && !pad; i++ )
				if( SDL_IsGameController( i ) )
					OpenPad( i );
		}
		break;

	case SDL_CONTROLLERBUTTONDOWN:
		MenuButton( event.cbutton.button, gameMode, trackID, paused );
		break;
#endif
	}
}

static bool Button( SDL_GameControllerButton button )
{
	return SDL_GameControllerGetButton( pad, button ) != 0;
}

static DWORD LiveGamepadInput()
{
	DWORD input = 0;

	if( !pad || !usePad )
		return 0;

	if( SDL_GameControllerGetAxis( pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT ) > TRIGGER_THRESHOLD )
		input |= KEY_P1_ACCEL;

	if( Button( SDL_CONTROLLER_BUTTON_A ) )
		input |= KEY_P1_BOOST;

	if( Button( SDL_CONTROLLER_BUTTON_B ) ||
		SDL_GameControllerGetAxis( pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT ) > TRIGGER_THRESHOLD )
	{
		input |= KEY_P1_BRAKE;
		input &= ~KEY_P1_ACCEL;
	}

	int x = SDL_GameControllerGetAxis( pad, SDL_CONTROLLER_AXIS_LEFTX );
	if( x < -STICK_DEADZONE || Button( SDL_CONTROLLER_BUTTON_DPAD_LEFT ) )
		input |= KEY_P1_LEFT;
	else if( x > STICK_DEADZONE || Button( SDL_CONTROLLER_BUTTON_DPAD_RIGHT ) )
		input |= KEY_P1_RIGHT;

	return input;
}
// The driving input for this tick, from the pad or from a recording
DWORD GamepadInput()
{
	return static_cast<DWORD>( ReplayGamepad( LiveGamepadInput() ) );
}
#endif
