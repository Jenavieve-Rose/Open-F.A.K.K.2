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

#include "../qcommon/q_shared.h"
#include "../qcommon/qcommon.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef DEDICATED
#	include <SDL3/SDL_version.h>

// Require a minimum version of SDL: the one vendored in vendor/sdl3.
#define MINSDL_MAJOR 3
#define MINSDL_MINOR 4
#define MINSDL_PATCH 20
#endif

// Console
void CON_Shutdown( void );
void CON_Init( void );
char *CON_Input( void );
void CON_Print( const char *message );

unsigned int CON_LogSize( void );
unsigned int CON_LogWrite( const char *in );
unsigned int CON_LogRead( char *out, unsigned int outSize );

char *Sys_BinaryPath( void );
char *Sys_BinaryPathRelative( const char *relative );

int Sys_Main( int argc, char **argv );
// Set before Sys_Main: run after Com_Init, after each Com_Frame, and at exit.
extern void ( *sys_initHook )( void );
extern void ( *sys_frameHook )( void );
extern void ( *sys_exitHook )( void );

#ifdef __APPLE__
char *Sys_StripAppBundle( char *pwd );
const char *Sys_RetailBasePath( void );
// the game program: copies the retail files into Application Support on first start (sys_osx_gamedata.m)
void Sys_PrepareGameData( int argc, char **argv );
// the installed app's session log in ~/Library/Logs/Open-F.A.K.K.2 (sys_osx_log.c, chunk 9.5)
void Sys_LogFileWrite( const char *msg );
void Sys_LogFileSignal( int signum );
void Sys_LogFileClose( void );
#else
#define Sys_LogFileWrite( msg ) ( (void)0 )
#define Sys_LogFileSignal( signum ) ( (void)0 )
#define Sys_LogFileClose( ) ( (void)0 )
#endif

void Sys_GLimpSafeInit( void );
void Sys_GLimpInit( void );
void Sys_PlatformInit( void );
#ifdef __APPLE__
// Open-F.A.K.K.2: no accent picker when a key is held (sys_osx.m)
void Sys_DisablePressAndHold( void );
// Open-F.A.K.K.2: runs one frame inside its own autorelease pool (sys_osx.m)
void Sys_FrameInPool( void ( *frame )( void ) );
#endif
void Sys_PlatformExit( void );
void Sys_SigHandler( int signal ) Q_NO_RETURN;
void Sys_ErrorDialog( const char *error );
void Sys_AnsiColorPrint( const char *msg );

int Sys_PID( void );
qboolean Sys_PIDIsRunning( int pid );

qboolean Sys_OpenFolderInPlatformFileManager( const char *path );

qboolean Sys_SetMaxFileLimit( void );

#ifdef PROTOCOL_HANDLER
char *Sys_ParseProtocolUri( const char *uri );
#endif


#include "new/sys_local_new.h"

#ifdef __cplusplus
}
#endif
