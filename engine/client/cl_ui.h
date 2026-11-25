/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
===========================================================================
Open-F.A.K.K.2 - what the client needs from the interface (chunk 6.1).

openmohaa's client calls into its uilib-based interface (cl_ui.cpp) from
the main loop, the parser and the screen code. The interface arrives in
chunk 6.4; until then the client reaches it only through these functions,
which cl_ui_stub.cpp implements as a headless interface (no menus, console
text to the terminal). Chunk 6.4 replaces the stub, not the callers.

This file is part of Open-F.A.K.K.2, under the GNU General Public License,
version 2 or later.
===========================================================================
*/
#pragma once

#include "../qcommon/q_shared.h"

#ifdef __cplusplus
extern "C" {
#endif

// lifetime
void     CL_InitializeUI( void );
void     CL_ShutdownUI( void );
void     UI_ResolutionChange( void );
void     UI_ClearState( void );

// loading
void     UI_BeginLoad( const char *pszMapName );
void     UI_EndLoad( void );
void     UI_ServerLoaded( void );
void     UI_UpdateLoadingScreen( void );

// menus
qboolean UI_MenuActive( void );
void     UI_MenuEscape( const char *name );
void     UI_PushMenu( const char *name );
void     UI_ForceMenuOff( qboolean force );
void     UI_FocusMenuIfExists( void );

// console
void     UI_PrintConsole( const char *msg );
void     UI_PrintDeveloperConsole( const char *msg );
void     UI_OpenConsole( void );
void     UI_CloseConsole( void );
qboolean UI_ConsoleIsOpen( void );

// keys and characters while the interface holds the keyboard
qboolean UI_MenuUp( void );
qboolean UI_BindActive( void );
void     UI_ToggleConsole( void );
void     UI_KeyEvent( int key, unsigned int time );
void     UI_CharEvent( int ch );

// server text: centre prints and positioned prints
void     UI_UpdateCenterPrint( const char *s, float alpha );
void     UI_UpdateLocationPrint( int x, int y, const char *s, float alpha );

// drawing, once per frame after the 3D view
void     UI_Update( void );

#ifdef __cplusplus
}
#endif
