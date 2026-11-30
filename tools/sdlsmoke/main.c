// SPDX-License-Identifier: GPL-2.0-or-later
/*
===========================================================================
Open-F.A.K.K.2 - fakksdlsmoke: test T2.16 (chunk 2.12).

Opens a window through the SDL 3 platform layer, reports its size in
points and pixels and the display scale, then pushes a scripted key press,
mouse button press and wheel step through SDL and checks that the ported
input code (engine/sdl/sdl_input.c) turns them into the engine's events.
Exit status 0 when every check passes.

On a machine with no display, SDL_VIDEO_DRIVER=offscreen runs the same
checks without a visible window (the CI uses a real display where it has
one; see .github/workflows/ci.yml).

This file is part of Open-F.A.K.K.2, under the GNU General Public License,
version 2 or later.
===========================================================================
*/
#include <SDL3/SDL.h>

#include <stdio.h>
#include <string.h>

#include "sdl_client.h"
#include "sdl_window.h"

void SmokeClient_Init( void ); // client_seam.c

static int failures = 0;

static void Check( int ok, const char *what )
{
	printf( "%s %s\n", ok ? "ok:  " : "FAIL:", what );
	if ( !ok ) {
		++failures;
	}
}

static void Push( SDL_Event *e )
{
	if ( !SDL_PushEvent( e ) ) {
		printf( "SDL_PushEvent failed: %s\n", SDL_GetError() );
		++failures;
	}
}

int main( int argc, char **argv )
{
	(void)argc;
	(void)argv;

	// The parts of the engine core the input code uses: memory, commands, cvars.
	Z_InitMemory();
	Cmd_Init();
	Cvar_Init();
	SmokeClient_Init();

	if ( !SDLW_Init() ) {
		return 1;
	}
	SDL_Window *window = SDLW_CreateWindow( "Open-F.A.K.K.2 SDL smoke test", 640, 480, SDLW_WINDOWED, SDLW_SURFACE_NONE );
	Check( window != NULL, "window opened" );
	if ( !window ) {
		SDLW_Shutdown();
		return 1;
	}

	int width, height, pixelWidth, pixelHeight;
	SDLW_GetSize( &width, &height );
	SDLW_GetPixelSize( &pixelWidth, &pixelHeight );
	const float density = SDLW_GetPixelDensity();
	const float scale   = SDLW_GetDisplayScale();
	printf( "window %dx%d points, %dx%d pixels, pixel density %.2f, display scale %.2f\n", width, height,
		pixelWidth, pixelHeight, (double)density, (double)scale );
	Check( width > 0 && height > 0, "window size reported" );
	Check( pixelWidth >= width && pixelHeight >= height, "pixel size at least the point size" );
	Check( density >= 1.0f && scale > 0.0f, "pixel density and display scale reported" );

	IN_Init( window );

	// The script: press and release A, press and release the left button, one wheel step up.
	const SDL_WindowID id = SDL_GetWindowID( window );
	SDL_Event          e;
	for ( int down = 1; down >= 0; --down ) {
		memset( &e, 0, sizeof( e ) );
		e.type          = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
		e.key.windowID  = id;
		e.key.key       = SDLK_A;
		e.key.scancode  = SDL_SCANCODE_A;
		e.key.down      = down != 0;
		Push( &e );
	}
	for ( int down = 1; down >= 0; --down ) {
		memset( &e, 0, sizeof( e ) );
		e.type           = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
		e.button.windowID = id;
		e.button.button  = SDL_BUTTON_LEFT;
		e.button.down    = down != 0;
		e.button.clicks  = 1;
		Push( &e );
	}
	memset( &e, 0, sizeof( e ) );
	e.type           = SDL_EVENT_MOUSE_WHEEL;
	e.wheel.windowID = id;
	e.wheel.y        = 1.0f;
	Push( &e );

	IN_Frame();

	// What the engine received, in order.
	int keyA[2] = { 0, 0 }, mouse1[2] = { 0, 0 }, wheel = 0, order = 0, sawA = 0;
	for ( int n = 0; n < 64; ++n ) {
		sysEvent_t ev = Com_GetSystemEvent();
		if ( ev.evType == SE_NONE ) {
			break;
		}
		if ( ev.evType == SE_KEY ) {
			printf( "event: key %d %s\n", ev.evValue, ev.evValue2 ? "down" : "up" );
			if ( ev.evValue == 'a' ) {
				keyA[ev.evValue2 ? 0 : 1]++;
				sawA = 1;
			} else if ( ev.evValue == K_MOUSE1 ) {
				mouse1[ev.evValue2 ? 0 : 1]++;
				order = order || !sawA; // the button must come after the key
			} else if ( ev.evValue == K_MWHEELUP && ev.evValue2 ) {
				wheel++;
			}
		}
		if ( ev.evPtr ) {
			Z_Free( ev.evPtr );
		}
	}
	Check( keyA[0] == 1 && keyA[1] == 1, "key A pressed and released" );
	Check( mouse1[0] == 1 && mouse1[1] == 1, "left mouse button pressed and released" );
	Check( wheel == 1, "wheel step up" );
	Check( !order, "events arrive in the order they were made" );

	IN_Shutdown();
	SDLW_Shutdown();
	printf( "%s\n", failures ? "SDL smoke test FAILED" : "SDL smoke test passed" );
	return failures ? 1 : 0;
}
