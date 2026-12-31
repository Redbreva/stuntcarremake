#ifndef _PLATFORM_WINDOW_H_
#define _PLATFORM_WINDOW_H_

// The game's window and its OpenGL context, with SDL 1.2, SDL 2 (platform/window.cpp)
// or SDL 3 (platform/window_sdl3.cpp).

struct WindowOptions
{
	int fullscreen;		// -f
	int desktop;		// -d: full screen at the desktop's size
	int nomsaa;			// -n
	int width, height;	// -w, -h: 0 if not given
	float scale;		// -s: 0 if not given
	bool hidden;		// --headless
	int display;		// --display: the screen to open on, 1 for the first; 0 if not given
	bool opengl;		// the renderer draws with OpenGL; if not (SDL 3's GPU API), the OpenGL
						// context the game still uses goes on a hidden window of its own
	bool frame;			// with the BBC-style frame (render/gpu/bbc_frame.h): its shape and size
};

extern int GL_MSAA;		// set when the window has multisampling

// Open the window, or exit with a message. Gives its size in window units.
void PlatformCreateWindow( const char *title, const WindowOptions &options, int *width, int *height );

// The size to draw at, in pixels (larger than the window size on a Retina screen)
void PlatformDrawableSize( int *width, int *height );

// Show the picture just drawn (OpenGL), or count it (a renderer that shows its own)
void PlatformSwap();

#ifdef USE_SDL3
struct SDL_Window;
// The window, for a renderer that doesn't use OpenGL; NULL if the window has the OpenGL context
SDL_Window *PlatformGPUWindow();
// The game's window, not the hidden one that holds OpenGL for a GPU renderer
bool PlatformIsGameWindow( unsigned int windowID );
#endif

#ifdef USE_SDL2
bool PlatformIsFullscreen();

// Keep the window's shape (800:480 when wide, else 4:3) while it is resized
void PlatformKeepAspect( int *width, int *height, bool wide );

// Milliseconds between screen refreshes
double PlatformRefreshPeriod();

// The name of the screen the window is on, or NULL
const char *PlatformDisplayName();

// OpenGL's swap interval: 0 no vsync, 1 vsync. Without OpenGL, the setting is kept for the renderer to use.
int PlatformGetSwapInterval();
void PlatformSetSwapInterval( int interval );
#endif

#ifdef __APPLE__
// Let macOS keep the window's shape, when dragging its edges and zooming it
void PlatformSetAspect( bool wide );

#endif

#if defined(__APPLE__) || defined(USE_SDL3)
// Cmd+Enter on the Mac, and the BBC-style frame's F10
void PlatformToggleFullscreen();
#endif

#endif
