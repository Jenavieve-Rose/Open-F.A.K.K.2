// SPDX-License-Identifier: GPL-2.0-or-later
/*
===========================================================================
Open-F.A.K.K.2 - the SDL 3 window (chunk 2.12). See sdl_window.h.

This file is part of Open-F.A.K.K.2, under the GNU General Public License,
version 2 or later.
===========================================================================
*/
#include <SDL3/SDL.h>

#include "sdl_window.h"
#include "../qcommon/qcommon.h"

static SDL_Window *sdlw_window = NULL;

qboolean SDLW_Init( void )
{
	if ( SDL_WasInit( SDL_INIT_VIDEO ) ) {
		return qtrue;
	}
	if ( !SDL_Init( SDL_INIT_VIDEO ) ) {
		Com_Printf( "SDL_Init( SDL_INIT_VIDEO ) failed: %s\n", SDL_GetError() );
		return qfalse;
	}
	Com_Printf( "SDL %d.%d.%d, video driver %s\n", SDL_VERSIONNUM_MAJOR( SDL_GetVersion() ),
		SDL_VERSIONNUM_MINOR( SDL_GetVersion() ), SDL_VERSIONNUM_MICRO( SDL_GetVersion() ),
		SDL_GetCurrentVideoDriver() );
	return qtrue;
}

/*
SDLW_SetIcon

Open-F.A.K.K.2: the game's icon on the window, the Dock and the taskbar,
from the BMP the build embeds (app/icon/icon-256.bmp; CMakeLists.txt).
*/
extern const unsigned char fakk2_icon_bmp[];
extern const size_t        fakk2_icon_bmp_size;

static void SDLW_SetIcon( SDL_Window *window )
{
	SDL_Surface *icon = SDL_LoadBMP_IO( SDL_IOFromConstMem( fakk2_icon_bmp, fakk2_icon_bmp_size ), true );

	if ( !icon ) {
		Com_Printf( "SDL_LoadBMP_IO (icon) failed: %s\n", SDL_GetError() );
		return;
	}
	SDL_SetWindowIcon( window, icon );
	SDL_DestroySurface( icon );
}

SDL_Window *SDLW_CreateWindow( const char *title, int width, int height, sdlwFullscreen_t fullscreen, sdlwSurface_t surface )
{
	SDL_WindowFlags flags = SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_RESIZABLE;

	if ( sdlw_window ) {
		return sdlw_window;
	}
	// an exclusive mode is set on the window before it goes full screen
	if ( fullscreen == SDLW_FULLSCREEN_DESKTOP ) {
		flags |= SDL_WINDOW_FULLSCREEN;
	}
	if ( surface == SDLW_SURFACE_VULKAN ) {
		flags |= SDL_WINDOW_VULKAN;
	} else if ( surface == SDLW_SURFACE_METAL ) {
		flags |= SDL_WINDOW_METAL;
	}
	sdlw_window = SDL_CreateWindow( title, width, height, flags );
	if ( !sdlw_window ) {
		Com_Printf( "SDL_CreateWindow failed: %s\n", SDL_GetError() );
		return NULL;
	}
	SDLW_SetIcon( sdlw_window );
	if ( fullscreen == SDLW_FULLSCREEN_EXCLUSIVE ) {
		SDL_DisplayMode mode;
		SDL_DisplayID   display = SDL_GetDisplayForWindow( sdlw_window );

		if ( SDL_GetClosestFullscreenDisplayMode( display, width, height, 0.0f, true, &mode ) ) {
			SDL_SetWindowFullscreenMode( sdlw_window, &mode );
			Com_Printf( "full screen: %dx%d at %.0f Hz\n", mode.w, mode.h, (double)mode.refresh_rate );
		} else {
			// no such mode: the display's own, borderless
			Com_Printf( "full screen: no mode near %dx%d (%s); using the desktop's\n", width, height, SDL_GetError() );
		}
		SDL_SetWindowFullscreen( sdlw_window, true );
	}
	SDL_ShowWindow( sdlw_window );
	SDL_SyncWindow( sdlw_window );
	return sdlw_window;
}

int SDLW_DisplayModes( int *width, int *height, int max )
{
	SDL_DisplayID    display;
	SDL_DisplayMode **modes;
	int              count = 0, n = 0, i, j;

	if ( !SDL_WasInit( SDL_INIT_VIDEO ) ) {
		return 0;
	}
	display = sdlw_window ? SDL_GetDisplayForWindow( sdlw_window ) : SDL_GetPrimaryDisplay();
	modes   = SDL_GetFullscreenDisplayModes( display, &count );
	if ( !modes ) {
		return 0;
	}
	// SDL lists the modes largest first
	for ( i = 0; i < count && n < max; i++ ) {
		const int w = modes[i]->w, h = modes[i]->h;
		qboolean  seen = qfalse;

		if ( w < 800 || h < 600 ) {
			continue;
		}
		for ( j = 0; j < n; j++ ) {
			if ( width[j] == w && height[j] == h ) {
				seen = qtrue;
				break;
			}
		}
		if ( !seen ) {
			width[n]  = w;
			height[n] = h;
			n++;
		}
	}
	SDL_free( modes );
	return n;
}

SDL_Window *SDLW_Window( void )
{
	return sdlw_window;
}

void SDLW_GetSize( int *width, int *height )
{
	*width = *height = 0;
	if ( sdlw_window ) {
		SDL_GetWindowSize( sdlw_window, width, height );
	}
}

void SDLW_GetPixelSize( int *width, int *height )
{
	*width = *height = 0;
	if ( sdlw_window ) {
		SDL_GetWindowSizeInPixels( sdlw_window, width, height );
	}
}

float SDLW_GetPixelDensity( void )
{
	return sdlw_window ? SDL_GetWindowPixelDensity( sdlw_window ) : 1.0f;
}

float SDLW_GetDisplayScale( void )
{
	return sdlw_window ? SDL_GetWindowDisplayScale( sdlw_window ) : 1.0f;
}

void SDLW_DestroyWindow( void )
{
	if ( sdlw_window ) {
		SDL_DestroyWindow( sdlw_window );
		sdlw_window = NULL;
	}
}

void SDLW_Shutdown( void )
{
	SDLW_DestroyWindow();
	if ( SDL_WasInit( SDL_INIT_VIDEO ) ) {
		SDL_QuitSubSystem( SDL_INIT_VIDEO );
	}
}
