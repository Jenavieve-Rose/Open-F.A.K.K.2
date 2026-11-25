// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - a headless interface for the client (chunk 6.1).
//
// Implements cl_ui.h with no menus and no drawing: the game starts from the
// command line (+map) and console text already reaches the terminal through
// Sys_Print. Chunk 6.4 replaces this file with the uilib interface.

#include "cl_ui.h"
#include "../qcommon/qcommon.h"

static qboolean ui_consoleOpen;

void CL_InitializeUI( void ) {}
void CL_ShutdownUI( void ) {}
void UI_ResolutionChange( void ) {}
void UI_ClearState( void ) {}

void UI_BeginLoad( const char *pszMapName ) { (void)pszMapName; }
void UI_EndLoad( void ) {}
void UI_ServerLoaded( void ) {}
void UI_UpdateLoadingScreen( void ) {}

qboolean UI_MenuActive( void ) { return qfalse; }
void UI_MenuEscape( const char *name ) { (void)name; }
void UI_PushMenu( const char *name ) { (void)name; }
void UI_ForceMenuOff( qboolean force ) { (void)force; }
void UI_FocusMenuIfExists( void ) {}

void UI_PrintConsole( const char *msg ) { (void)msg; }
void UI_PrintDeveloperConsole( const char *msg ) { (void)msg; }
void UI_OpenConsole( void ) { ui_consoleOpen = qtrue; }
void UI_CloseConsole( void ) { ui_consoleOpen = qfalse; }
qboolean UI_ConsoleIsOpen( void ) { return ui_consoleOpen; }

qboolean UI_MenuUp( void ) { return qfalse; }
qboolean UI_BindActive( void ) { return qfalse; }
void UI_ToggleConsole( void ) { ui_consoleOpen = ui_consoleOpen ? qfalse : qtrue; }
void UI_KeyEvent( int key, unsigned int time ) { (void)key; (void)time; }
void UI_CharEvent( int ch ) { (void)ch; }

// The game's centre prints reach the terminal until the HUD draws them.
void UI_UpdateCenterPrint( const char *s, float alpha ) { (void)alpha; Com_Printf( "%s\n", s ); }
void UI_UpdateLocationPrint( int x, int y, const char *s, float alpha ) { (void)x; (void)y; (void)alpha; Com_Printf( "%s\n", s ); }

void UI_Update( void ) {}
