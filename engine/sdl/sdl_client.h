// SPDX-License-Identifier: GPL-2.0-or-later
/*
===========================================================================
Open-F.A.K.K.2 - what the SDL 3 platform layer needs from the client
(chunk 2.12).

The donor's sdl_input.c reached into the client's globals (cls, clc, keys).
The client arrives in phase 6, so the platform layer reads it through these
functions instead. engine/client implements them then; until it does, a
program that links the platform layer supplies them (tools/sdlsmoke).

This file is part of Open-F.A.K.K.2, under the GNU General Public License,
version 2 or later.
===========================================================================
*/
#pragma once

#include "../qcommon/q_shared.h"
#include "../qcommon/qcommon.h"
#include "../client/keycodes.h"

// Key_GetCatcher: the KEYCATCH_* layers that hold the keyboard.
int         CL_KeyCatchers( void );
// The client is between disconnected (main menu) and active (in game).
qboolean    CL_IsLoading( void );
// The video mode is full screen.
qboolean    CL_IsFullscreen( void );

// The key-binding system (client/keys.h).
qboolean    Key_IsDown( int keynum );
int         Key_StringToKeynum( const char *str );
const char *Key_KeynumToString( int keynum );
const char *Key_GetBinding( int keynum );

// "Console" key characters or key names, space separated (cl_consoleKeys).
extern cvar_t *cl_consoleKeys;

// Joystick axis scales and assignments (client/cl_main.c).
extern cvar_t *j_pitch, *j_yaw, *j_forward, *j_side, *j_up;
extern cvar_t *j_pitch_axis, *j_yaw_axis, *j_forward_axis, *j_side_axis, *j_up_axis;
