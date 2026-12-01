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

#ifndef __APPLE__
#error This file is for Mac OS X only. You probably should not compile it.
#endif

// Please note that this file is just some Mac-specific bits. Most of the
// Mac OS X code is shared with other Unix platforms in sys_unix.c ...

#include "../qcommon/q_shared.h"
#include "../qcommon/qcommon.h"
#include "sys_local.h"

#include <sys/stat.h>

#import <Carbon/Carbon.h>
#import <Cocoa/Cocoa.h>

/*
==============
Sys_Dialog

Display an OS X dialog box
==============
*/
dialogResult_t Sys_Dialog( dialogType_t type, const char *message, const char *title )
{
	dialogResult_t result = DR_OK;
	NSAlert *alert = [NSAlert new];

	[alert setMessageText: [NSString stringWithUTF8String: title]];
	[alert setInformativeText: [NSString stringWithUTF8String: message]];

	if( type == DT_ERROR )
		[alert setAlertStyle: NSAlertStyleCritical];
	else
		[alert setAlertStyle: NSAlertStyleWarning];

	switch( type )
	{
		default:
			[alert runModal];
			result = DR_OK;
			break;

		case DT_YES_NO:
			[alert addButtonWithTitle: @"Yes"];
			[alert addButtonWithTitle: @"No"];
			switch( [alert runModal] )
			{
				default:
				case NSAlertFirstButtonReturn: result = DR_YES; break;
				case NSAlertSecondButtonReturn: result = DR_NO; break;
			}
			break;

		case DT_OK_CANCEL:
			[alert addButtonWithTitle: @"OK"];
			[alert addButtonWithTitle: @"Cancel"];

			switch( [alert runModal] )
			{
				default:
				case NSAlertFirstButtonReturn: result = DR_OK; break;
				case NSAlertSecondButtonReturn: result = DR_CANCEL; break;
			}
			break;
	}

	[alert release];

	return result;
}

/*
=================
Sys_StripAppBundle

Discovers if passed dir is suffixed with the directory structure of a Mac OS X
.app bundle. If it is, the .app directory structure is stripped off the end and
the result is returned. If not, dir is returned untouched.
=================
*/
char *Sys_StripAppBundle( char *dir )
{
	static char cwd[MAX_OSPATH];

	Q_strncpyz(cwd, dir, sizeof(cwd));
	if(strcmp(Sys_Basename(cwd), "MacOS"))
		return dir;
	Q_strncpyz(cwd, Sys_Dirname(cwd), sizeof(cwd));
	if(strcmp(Sys_Basename(cwd), "Contents"))
		return dir;
	Q_strncpyz(cwd, Sys_Dirname(cwd), sizeof(cwd));
	if(!strstr(Sys_Basename(cwd), ".app"))
		return dir;
	Q_strncpyz(cwd, Sys_Dirname(cwd), sizeof(cwd));
	return cwd;
}

/*
=================
Sys_RetailBasePath

Finds the retail installation: the folder that holds the "fakk" game folder.
Looks, in order, at
  1. the FAKK2_DATA_DIR environment variable (the path of the fakk folder),
  2. the fakk folder chosen in the app (GameDataPath in org.openfakk2.Open-FAKK2).
A candidate counts only when it is named "fakk" and holds pak0.pk3.
Returns NULL when neither is set; "+set fs_basepath" still overrides either.
=================
*/
static qboolean Sys_IsRetailGameFolder( const char *fakkPath )
{
	char pak0[ MAX_OSPATH ];
	struct stat st;

	if( !fakkPath || !*fakkPath || Q_stricmp( Sys_Basename( (char *)fakkPath ), BASEGAME ) ) {
		return qfalse;
	}
	Com_sprintf( pak0, sizeof( pak0 ), "%s/pak0.pk3", fakkPath );
	return stat( pak0, &st ) == 0 && S_ISREG( st.st_mode );
}

const char *Sys_RetailBasePath( void )
{
	static char basePath[ MAX_OSPATH ];
	char fakkPath[ MAX_OSPATH ];
	const char *env;

	env = getenv( "FAKK2_DATA_DIR" );
	if( env && Sys_IsRetailGameFolder( env ) ) {
		Q_strncpyz( fakkPath, env, sizeof( fakkPath ) );
		Q_strncpyz( basePath, Sys_Dirname( fakkPath ), sizeof( basePath ) );
		return basePath;
	}

	@autoreleasepool {
		NSUserDefaults *appSettings = [[[NSUserDefaults alloc] initWithSuiteName:@"org.openfakk2.Open-FAKK2"] autorelease];
		NSString *saved = [appSettings stringForKey:@"GameDataPath"];
		if( saved.length > 0 && Sys_IsRetailGameFolder( saved.fileSystemRepresentation ) ) {
			Q_strncpyz( fakkPath, saved.fileSystemRepresentation, sizeof( fakkPath ) );
			Q_strncpyz( basePath, Sys_Dirname( fakkPath ), sizeof( basePath ) );
			return basePath;
		}
	}

	return NULL;
}

/*
==============
Sys_DisablePressAndHold

Open-F.A.K.K.2: the game keeps SDL's text input on for the console and the
menus, and with it on macOS answers a held key with the accent picker
instead of repeating it. Registered defaults last only for this run and
apply only to this program.
==============
*/
void Sys_DisablePressAndHold( void )
{
	[[NSUserDefaults standardUserDefaults] registerDefaults:@{ @"ApplePressAndHoldEnabled" : @NO }];
}

/*
==============
Sys_FrameInPool

Open-F.A.K.K.2 (suite T8.4): the main loop never returns to an event loop
that would drain an autorelease pool, so every Objective-C object a frame
autoreleases (Metal's command encoders and drawables, the arrays and
dictionaries behind them) was kept for the life of the process: about 9 MB
a minute at 120 frames a second. Each frame now drains its own pool.
==============
*/
void Sys_FrameInPool( void ( *frame )( void ) )
{
	@autoreleasepool {
		frame();
	}
}
