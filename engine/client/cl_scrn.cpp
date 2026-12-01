/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
// cl_scrn.c -- master for refresh, status bar, console, chat, notify, etc

// Open-F.A.K.K.2 (chunk 6.1): openmohaa's frame drawing, without its 2D text
// helpers (the interface draws text, chunk 6.4), cinematics or stereo: begin
// the frame, let cgame draw the 3D view and its 2D layer, let the interface
// draw over it, end the frame.

#include "client.h"
#include "../fakkcompat/fakkcompat.h"

static qboolean	scr_initialized;		// ready to draw

static cvar_t	*cl_debuggraph;
static cvar_t	*cl_graphheight;
static cvar_t	*cl_graphscale;
static cvar_t	*cl_graphshift;

/*
================
SCR_AdjustFrom640

Adjusted for resolution and screen aspect ratio
================
*/
void SCR_VirtualScale( float scale[2] ) {
	scale[0] = cls.glconfig.vidWidth / 640.0f;
	scale[1] = cls.glconfig.vidHeight / 480.0f;
}

void SCR_AdjustFrom640( float *x, float *y, float *w, float *h ) {
	float	scale[2];
	float	xscale;
	float	yscale;

	// scale for screen sizes
	SCR_VirtualScale( scale );
	xscale = scale[0];
	yscale = scale[1];
	if ( x ) {
		*x *= xscale;
	}
	if ( y ) {
		*y *= yscale;
	}
	if ( w ) {
		*w *= xscale;
	}
	if ( h ) {
		*h *= yscale;
	}
}

/*
================
SCR_FillRect

Coordinates are 640*480 virtual values
=================
*/
void SCR_FillRect( float x, float y, float width, float height, const float *color ) {
	re->SetColor( color );

	SCR_AdjustFrom640( &x, &y, &width, &height );
	re->DrawStretchPic( x, y, width, height, 0, 0, 0, 0, cls.whiteShader );

	re->SetColor( NULL );
}

/*
================
SCR_DrawPic

Coordinates are 640*480 virtual values
=================
*/
void SCR_DrawPic( float x, float y, float width, float height, qhandle_t hShader ) {
	SCR_AdjustFrom640( &x, &y, &width, &height );
	re->DrawStretchPic( x, y, width, height, 0, 0, 1, 1, hShader );
}

/*
================
SCR_DrawNamedPic

Coordinates are 640*480 virtual values
=================
*/
void SCR_DrawNamedPic( float x, float y, float width, float height, const char *picname ) {
	qhandle_t	hShader;

	hShader = re->RegisterShader( picname );
	SCR_AdjustFrom640( &x, &y, &width, &height );
	re->DrawStretchPic( x, y, width, height, 0, 0, 1, 1, hShader );
}

/*
===============================================================================

DEBUG GRAPH

===============================================================================
*/

static	int			current;
static	float		values[1024];

/*
==============
SCR_DebugGraph
==============
*/
void SCR_DebugGraph( float value )
{
	values[current] = value;
	current = ( current + 1 ) % ARRAY_LEN( values );
}

/*
==============
SCR_DrawDebugGraph
==============
*/
static void SCR_DrawDebugGraph( void )
{
	int		a, x, y, w, i, h;
	float	v;

	//
	// draw the graph
	//
	w = cls.glconfig.vidWidth;
	x = 0;
	y = cls.glconfig.vidHeight;
	re->SetColor( g_color_table[0] );
	re->DrawStretchPic( x, y - cl_graphheight->integer,
		w, cl_graphheight->integer, 0, 0, 0, 0, cls.whiteShader );
	re->SetColor( NULL );

	for ( a = 0 ; a < w ; a++ )
	{
		i = ( ARRAY_LEN( values ) + current - 1 - ( a % ARRAY_LEN( values ) ) ) % ARRAY_LEN( values );
		v = values[i];
		v = v * cl_graphscale->integer + cl_graphshift->integer;

		if ( v < 0 ) {
			v += cl_graphheight->integer * ( 1 + (int)( -v / cl_graphheight->integer ) );
		}
		h = (int)v % cl_graphheight->integer;
		re->DrawStretchPic( x + w - 1 - a, y - h, 1, h, 0, 0, 0, 0, cls.whiteShader );
	}
}

//=============================================================================

/*
==================
SCR_Init
==================
*/
void SCR_Init( void ) {
	cl_debuggraph = Cvar_Get( "debuggraph", "0", CVAR_CHEAT );
	cl_graphheight = Cvar_Get( "graphheight", "32", CVAR_CHEAT );
	cl_graphscale = Cvar_Get( "graphscale", "1", CVAR_CHEAT );
	cl_graphshift = Cvar_Get( "graphshift", "0", CVAR_CHEAT );

	scr_initialized = qtrue;
}


//=======================================================

/*
==================
SCR_DrawScreenField
==================
*/
// The game's 3D view. The interface draws it (cl_uiview3d.cpp View3D::Draw,
// openmohaa's way), then cgame's 2D, the game's fades and letterbox, and
// the centre prints over it.
void SCR_DrawScreenField( void ) {
	switch ( clc.state ) {
	case CA_UNINITIALIZED:
		Com_Error( ERR_FATAL, "SCR_DrawScreenField: clc.state == CA_UNINITIALIZED" );
		break;
	case CA_LOADING:
	case CA_PRIMED:
		// draw the game information screen and loading progress
		if ( cge ) {
			CL_CGameRendering( STEREO_CENTER );
		}
		break;
	case CA_ACTIVE:
		CL_CGameRendering( STEREO_CENTER );
		FC_CGameExerciseDraw();
		break;
	default:
		break;
	}

	if ( cl_debuggraph->integer || cl_timegraph->integer || cl_debugMove->integer ) {
		SCR_DrawDebugGraph();
	}
}

/*
==================
SCR_SaveShot

Open-F.A.K.K.2 (BUG-007): a saved game's picture. Retail wrote save/<slot>.tga
with each save, 256 x 256: the game's view and HUD squeezed, no menus, which
the load/save menu shows (LoadSaveShot). "saveshot <path> <width> <height>"
(openmohaa's name; the server sends it after savegame) draws one frame with
the menus hidden (cls.no_menus) and has the renderer write it scaled. Saving
runs from the command buffer before the server's next snapshot, so the frame
is the game as saved; with no game on screen yet (the autosave at a level
change) the picture waits for the first frame in the game.
==================
*/
static char	scr_saveShotPath[MAX_QPATH];
static int	scr_saveShotWidth, scr_saveShotHeight;

static void SCR_TakeSaveShot( void ) {
	if ( !scr_saveShotPath[0] || !scr_initialized || !re || !cls.rendererRegistered ) {
		return;
	}
	if ( clc.state != CA_ACTIVE || !cl.snap.valid ) {
		return;
	}

	re->BeginFrame( STEREO_CENTER );
	cls.no_menus = qtrue;
	UI_Update();
	cls.no_menus = qfalse;
	Cmd_ExecuteString( va( "screenshot %s %d %d", scr_saveShotPath, scr_saveShotWidth, scr_saveShotHeight ) );
	re->EndFrame( NULL, NULL );

	scr_saveShotPath[0] = '\0';
}

void SCR_SaveShot_f( void ) {
	if ( Cmd_Argc() != 4 ) {
		Com_Printf( "usage: saveshot <path> <width> <height>\n" );
		return;
	}
	Q_strncpyz( scr_saveShotPath, Cmd_Argv( 1 ), sizeof( scr_saveShotPath ) );
	scr_saveShotWidth = atoi( Cmd_Argv( 2 ) );
	scr_saveShotHeight = atoi( Cmd_Argv( 3 ) );
	SCR_TakeSaveShot();
}

void SCR_CancelSaveShot( void ) {
	scr_saveShotPath[0] = '\0';
}

/*
==================
SCR_UpdateScreen

This is called every frame, and can also be called explicitly to flush
text to the screen.
==================
*/
void SCR_UpdateScreen( void ) {
	static qboolean screen_recursive;

	if ( !scr_initialized || !re ) {
		return;				// not initialized yet
	}

	if ( screen_recursive ) {
		// already called
		return;
	}

	screen_recursive = qtrue;

	CL_StartHunkUsers( qfalse );

	// a saved game's picture still owed (see SCR_SaveShot)
	SCR_TakeSaveShot();

	// the interface draws the whole frame, the game's view among its widgets
	re->BeginFrame( STEREO_CENTER );
	UI_Update();
	re->EndFrame( NULL, NULL );

	screen_recursive = qfalse;
}
