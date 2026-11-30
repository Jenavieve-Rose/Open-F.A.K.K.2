// SPDX-License-Identifier: GPL-2.0-or-later
/*
===========================================================================
Open-F.A.K.K.2 - the SDL 3 window (chunk 2.12).

Replaces the donor's sdl_glimp.c, which created an OpenGL context. The
renderers are Vulkan and Metal (design doc), so the window here carries no
context: the renderer asks for a Vulkan or Metal surface on it. Sizes come in
two units: the window size in points and the drawable size in pixels, which
differ on high-density displays by the display scale.

This file is part of Open-F.A.K.K.2, under the GNU General Public License,
version 2 or later.
===========================================================================
*/
#pragma once

#include "../qcommon/q_shared.h"

typedef struct SDL_Window SDL_Window;

typedef enum {
	SDLW_SURFACE_NONE,   // no renderer surface (tests, the smoke tool)
	SDLW_SURFACE_VULKAN, // SDL_WINDOW_VULKAN
	SDLW_SURFACE_METAL   // SDL_WINDOW_METAL (macOS)
} sdlwSurface_t;

// Starts SDL's video subsystem. Returns qfalse (and prints why) on failure.
qboolean    SDLW_Init( void );
typedef enum {
	SDLW_WINDOWED,          // a resizable window of the given size
	SDLW_FULLSCREEN_DESKTOP, // borderless, covering the display at its own mode
	SDLW_FULLSCREEN_EXCLUSIVE // the display switched to the mode nearest the given size
} sdlwFullscreen_t;

// Opens the one game window. width and height are in points.
SDL_Window *SDLW_CreateWindow( const char *title, int width, int height, sdlwFullscreen_t fullscreen, sdlwSurface_t surface );
// The sizes, in points, of the full-screen modes of the window's display (or
// the primary one): distinct, largest first, none under 800 by 600. Returns
// how many were written to width/height (at most max).
int         SDLW_DisplayModes( int *width, int *height, int max );
SDL_Window *SDLW_Window( void );
// Window size in points, drawable size in pixels, and pixels per point.
void        SDLW_GetSize( int *width, int *height );
void        SDLW_GetPixelSize( int *width, int *height );
float       SDLW_GetPixelDensity( void );
// The display's content scale (the user's UI scaling setting).
float       SDLW_GetDisplayScale( void );
void        SDLW_DestroyWindow( void );
void        SDLW_Shutdown( void );
