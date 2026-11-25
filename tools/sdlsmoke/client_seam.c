// SPDX-License-Identifier: GPL-2.0-or-later
/*
===========================================================================
Open-F.A.K.K.2 - fakksdlsmoke: the client side of sdl_client.h, as a
program with no client sees it (no key catchers, never loading, windowed).
engine/client replaces these in phase 6.

This file is part of Open-F.A.K.K.2, under the GNU General Public License,
version 2 or later.
===========================================================================
*/
#include "sdl_client.h"

cvar_t *cl_consoleKeys;
cvar_t *j_pitch, *j_yaw, *j_forward, *j_side, *j_up;
cvar_t *j_pitch_axis, *j_yaw_axis, *j_forward_axis, *j_side_axis, *j_up_axis;

// The client's input cvars, with the donor's defaults (client/cl_main.c).
void SmokeClient_Init( void )
{
	cl_consoleKeys = Cvar_Get( "cl_consoleKeys", "~ ` 0x7e 0x60", CVAR_ARCHIVE );
	j_pitch        = Cvar_Get( "j_pitch", "0.022", CVAR_ARCHIVE );
	j_yaw          = Cvar_Get( "j_yaw", "-0.022", CVAR_ARCHIVE );
	j_forward      = Cvar_Get( "j_forward", "-0.25", CVAR_ARCHIVE );
	j_side         = Cvar_Get( "j_side", "0.25", CVAR_ARCHIVE );
	j_up           = Cvar_Get( "j_up", "0", CVAR_ARCHIVE );
	j_pitch_axis   = Cvar_Get( "j_pitch_axis", "3", CVAR_ARCHIVE );
	j_yaw_axis     = Cvar_Get( "j_yaw_axis", "2", CVAR_ARCHIVE );
	j_forward_axis = Cvar_Get( "j_forward_axis", "1", CVAR_ARCHIVE );
	j_side_axis    = Cvar_Get( "j_side_axis", "0", CVAR_ARCHIVE );
	j_up_axis      = Cvar_Get( "j_up_axis", "4", CVAR_ARCHIVE );
}

void CL_SetMousePos( int x, int y )
{
	(void)x;
	(void)y;
}

int CL_KeyCatchers( void )
{
	return 0;
}

qboolean CL_IsLoading( void )
{
	return qfalse;
}

qboolean CL_IsFullscreen( void )
{
	return qfalse;
}

qboolean Key_IsDown( int keynum )
{
	(void)keynum;
	return qfalse;
}

int Key_StringToKeynum( const char *str )
{
	// Single characters are their own key numbers, as in the client.
	if ( str && str[0] && !str[1] ) {
		return (unsigned char)str[0];
	}
	return -1;
}

const char *Key_GetBinding( int keynum )
{
	(void)keynum;
	return "";
}

// The rest of what engine/null/null_input.c gave the headless programs.
void Sys_SendKeyEvents( void )
{
}

void Key_KeynameCompletion( void ( *callback )( const char *s ) )
{
	(void)callback;
}

void IN_Activate( qboolean active )
{
	(void)active;
}

void IN_MouseEvent( int mstate )
{
	(void)mstate;
}
