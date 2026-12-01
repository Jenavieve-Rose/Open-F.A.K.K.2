// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - where the game's retail data lives on macOS.
//
// The game plays from its own copy of the files it needs, kept in
//   ~/Library/Application Support/Open-F.A.K.K.2/Game/fakk
// (pak0.pk3 to pak5.pk3, default.cfg, and each language folder's paks). On
// the first start without that copy, the game finds an installation (the
// folder chosen in the launcher, or a search of the usual places) or asks for
// one, checks it (chunk 9.1: every pak a zip, pak0 there; an install without
// the 1.4 patches only if the player agrees; enough disk space), and copies
// those files there. On an APFS volume the copy is a clone:
// instant, and it takes no more disk space. The installation is left as it
// was. FAKK2_DATA_DIR (the tests, developers) is read in place and never
// copied.

#ifndef __APPLE__
#error This file is for macOS only.
#endif

#include "../qcommon/q_shared.h"
#include "../qcommon/qcommon.h"
#include "sys_local.h"

#include <stdatomic.h>
#include <sys/stat.h>
#include <unistd.h>

#import <Cocoa/Cocoa.h>

static NSString *const kSettingsSuite   = @"org.openfakk2.Open-FAKK2";
static NSString *const kGameDataPathKey = @"GameDataPath";

/* the language folders the retail 1.4 installation ships */
static NSString *const kLanguages[] = { @"enu", @"deu", @"fra", @"esp", @"ita", @"rus" };

static qboolean Sys_IsRetailGameFolder( const char *fakkPath )
{
	char        pak0[ MAX_OSPATH ];
	struct stat st;

	if ( !fakkPath || !*fakkPath || Q_stricmp( Sys_Basename( (char *)fakkPath ), BASEGAME ) ) {
		return qfalse;
	}
	Com_sprintf( pak0, sizeof( pak0 ), "%s/pak0.pk3", fakkPath );
	return stat( pak0, &st ) == 0 && S_ISREG( st.st_mode );
}

static BOOL IsGameFolder( NSString *fakk )
{
	return fakk.length > 0 && Sys_IsRetailGameFolder( fakk.fileSystemRepresentation );
}

/* the home folder as the engine's home path finds it ($HOME, sys_unix.c),
   so the copy sits beside the configs and saves */
static NSString *Home( void )
{
	const char *home = getenv( "HOME" );
	return home && *home ? [ NSString stringWithUTF8String:home ] : NSHomeDirectory();
}

/* ~/Library/Application Support/Open-F.A.K.K.2/Game: the folder that holds the copy's "fakk" */
static NSString *CopyBase( void )
{
	return [ Home() stringByAppendingPathComponent:@"Library/Application Support/" HOMEPATH_NAME "/Game" ];
}

static NSString *CopyFakk( void )
{
	NSString *base = CopyBase();
	return base ? [ base stringByAppendingPathComponent:@BASEGAME ] : nil;
}

/* a folder the user chose may be the installation or its "fakk" */
static NSString *GameFolderIn( NSString *path )
{
	if ( IsGameFolder( path ) ) {
		return path;
	}
	NSString *inside = [ path stringByAppendingPathComponent:@BASEGAME ];
	return IsGameFolder( inside ) ? inside : nil;
}

/*
=================
Sys_RetailBasePath

The folder that holds the "fakk" game folder, in order:
  1. FAKK2_DATA_DIR (the path of a fakk folder), read in place,
  2. the game's own copy in Application Support,
  3. the fakk folder chosen in the launcher (GameDataPath), read in place
     (the game copies it on its next start; see Sys_PrepareGameData).
A candidate counts only when it is named "fakk" and holds pak0.pk3. Returns
NULL when none is found; "+set fs_basepath" still overrides it.
=================
*/
const char *Sys_RetailBasePath( void )
{
	static char basePath[ MAX_OSPATH ];
	char        fakkPath[ MAX_OSPATH ];
	const char *env = getenv( "FAKK2_DATA_DIR" );

	if ( env && Sys_IsRetailGameFolder( env ) ) {
		Q_strncpyz( fakkPath, env, sizeof( fakkPath ) );
		Q_strncpyz( basePath, Sys_Dirname( fakkPath ), sizeof( basePath ) );
		return basePath;
	}

	@autoreleasepool {
		NSString *found = CopyFakk();
		if ( !IsGameFolder( found ) ) {
			NSUserDefaults *settings = [ [ NSUserDefaults alloc ] initWithSuiteName:kSettingsSuite ];
			found                    = GameFolderIn( [ settings stringForKey:kGameDataPathKey ] );
		}
		if ( found ) {
			Q_strncpyz( basePath, found.stringByDeletingLastPathComponent.fileSystemRepresentation,
			            sizeof( basePath ) );
			return basePath;
		}
	}
	return NULL;
}

/* --- finding an installation ------------------------------------------------ */

static BOOL IsPrivacyProtected( NSString *path )
{
	/* reading these asks the user for permission; the search never does */
	NSString *home = Home();
	for ( NSString *name in @[ @"Desktop", @"Documents", @"Downloads" ] ) {
		NSString *guarded = [ home stringByAppendingPathComponent:name ];
		if ( [ path isEqualToString:guarded ] || [ path hasPrefix:[ guarded stringByAppendingString:@"/" ] ] ) {
			return YES;
		}
	}
	return NO;
}

/* a "fakk" in <dir>/<child>/fakk or <dir>/fakk */
static NSString *SearchFolder( NSString *dir )
{
	if ( IsPrivacyProtected( dir ) ) {
		return nil;
	}
	NSString *here = GameFolderIn( dir );
	if ( here ) {
		return here;
	}
	NSArray<NSString *> *children = [ [ NSFileManager defaultManager ] contentsOfDirectoryAtPath:dir error:nil ];
	for ( NSString *child in [ children sortedArrayUsingSelector:@selector( localizedStandardCompare: ) ] ) {
		if ( [ child hasPrefix:@"." ] ) {
			continue;
		}
		NSString *found = GameFolderIn( [ dir stringByAppendingPathComponent:child ] );
		if ( found ) {
			return found;
		}
	}
	return nil;
}

/* The installation to copy from: the launcher's choice, else the folders
   around the game itself, the Applications folders, ~/Games and the C:
   drives of CrossOver and Wine. */
static NSString *LocateInstallation( void )
{
	NSUserDefaults *settings = [ [ NSUserDefaults alloc ] initWithSuiteName:kSettingsSuite ];
	NSString       *chosen   = GameFolderIn( [ settings stringForKey:kGameDataPathKey ] );
	if ( chosen ) {
		return chosen;
	}

	NSMutableArray<NSString *> *places = [ NSMutableArray array ];
	NSString                   *home   = Home();
	/* up from the program (out of its .app), to the home folder */
	NSString *dir = [ NSBundle mainBundle ].executablePath.stringByResolvingSymlinksInPath.stringByDeletingLastPathComponent;
	for ( int up = 0; up < 8 && dir.length > 1 && ![ dir isEqualToString:home ]; up++ ) {
		[ places addObject:dir ];
		dir = dir.stringByDeletingLastPathComponent;
	}
	[ places addObjectsFromArray:@[ @"/Applications", [ home stringByAppendingPathComponent:@"Applications" ],
		                            [ home stringByAppendingPathComponent:@"Games" ] ] ];
	NSString *bottles = [ home stringByAppendingPathComponent:@"Library/Application Support/CrossOver/Bottles" ];
	NSArray<NSString *> *drives = @[ [ home stringByAppendingPathComponent:@".wine/drive_c" ] ];
	for ( NSString *bottle in [ [ NSFileManager defaultManager ] contentsOfDirectoryAtPath:bottles error:nil ] ) {
		drives = [ drives arrayByAddingObject:[ bottles stringByAppendingFormat:@"/%@/drive_c", bottle ] ];
	}
	for ( NSString *drive in drives ) {
		for ( NSString *programs in @[ @"Program Files (x86)", @"Program Files", @"GOG Games", @"Games" ] ) {
			[ places addObject:[ drive stringByAppendingPathComponent:programs ] ];
		}
	}

	for ( NSString *place in places ) {
		NSString *found = SearchFolder( place );
		if ( found ) {
			return found;
		}
	}
	return nil;
}

/* --- checking an installation (chunk 9.1) ------------------------------------ */

static NSArray<NSString *> *NeededFilesIn( NSString *fakk );

/* the paks of the retail 1.4 installation the suites are run against; pak0
   is the game, the others its patches */
static NSString *const kRetailPaks[] = { @"pak0.pk3", @"pak1.pk3", @"pak4.pk3", @"pak5.pk3" };

/* a pk3 is a zip: it starts with a local file header, "PK\3\4" */
static BOOL LooksLikeZip( NSString *path )
{
	NSFileHandle *file = [ NSFileHandle fileHandleForReadingAtPath:path ];
	NSData       *head = [ file readDataUpToLength:4 error:nil ];
	[ file closeAndReturnError:nil ];
	static const unsigned char magic[ 4 ] = { 'P', 'K', 3, 4 };
	return head.length == 4 && memcmp( head.bytes, magic, 4 ) == 0;
}

/* Why the installation cannot be played (a damaged or missing pak), or nil.
   `missing` gets the retail 1.4 paks that are not there. */
static NSString *CheckInstallation( NSString *fakk, NSMutableArray<NSString *> *missing )
{
	NSFileManager *fm = [ NSFileManager defaultManager ];
	for ( NSString *pak in [ NSArray arrayWithObjects:kRetailPaks count:4 ] ) {
		if ( ![ fm fileExistsAtPath:[ fakk stringByAppendingPathComponent:pak ] ] ) {
			[ missing addObject:pak ];
		}
	}
	if ( [ missing containsObject:@"pak0.pk3" ] ) {
		return @"pak0.pk3, the game's main data, is not there.";
	}
	for ( NSString *file in NeededFilesIn( fakk ) ) {
		if ( [ file.pathExtension caseInsensitiveCompare:@"pk3" ] == NSOrderedSame &&
		     !LooksLikeZip( [ fakk stringByAppendingPathComponent:file ] ) ) {
			return [ NSString stringWithFormat:@"%@ is damaged: it is not a pk3 (zip) file. Copy it again from "
			                                   @"the game's disc or download, or reinstall the game.",
			                                   file ];
		}
	}
	return nil;
}

/* The copy needs the space of the files unless it is a clone on the same
   APFS volume; a message when the volume of the copy is too full, or nil. */
static NSString *CheckFreeSpace( NSString *fakk, unsigned long long total )
{
	NSFileManager *fm   = [ NSFileManager defaultManager ];
	NSString      *dest = CopyBase().stringByDeletingLastPathComponent;
	[ fm createDirectoryAtPath:dest withIntermediateDirectories:YES attributes:nil error:nil ];
	NSNumber *fromVolume = [ fm attributesOfItemAtPath:fakk error:nil ][ NSFileSystemNumber ];
	NSNumber *toVolume   = [ fm attributesOfItemAtPath:dest error:nil ][ NSFileSystemNumber ];
	if ( fromVolume && [ fromVolume isEqual:toVolume ] ) {
		return nil;
	}
	NSURL    *url = [ NSURL fileURLWithPath:dest ];
	NSNumber *free = nil;
	[ url getResourceValue:&free forKey:NSURLVolumeAvailableCapacityForImportantUsageKey error:nil ];
	const unsigned long long needed = total + 64ull * 1024 * 1024;
	if ( free && free.unsignedLongLongValue < needed ) {
		return [ NSString stringWithFormat:@"The game's files take %@, and the disk with your home folder has %@ "
		                                   @"free. Free some space and start Open-F.A.K.K.2 again.",
		                                   [ NSByteCountFormatter stringFromByteCount:(long long)total
		                                                                   countStyle:NSByteCountFormatterCountStyleFile ],
		                                   [ NSByteCountFormatter stringFromByteCount:free.longLongValue
		                                                                   countStyle:NSByteCountFormatterCountStyleFile ] ];
	}
	return nil;
}

/* --- the copy ----------------------------------------------------------------- */

/* The files the game reads, relative to "fakk": its paks, default.cfg, and
   the paks of each language folder present. Not the Windows programs, the
   saves or the logs. */
static NSArray<NSString *> *NeededFilesIn( NSString *fakk )
{
	NSFileManager       *fm    = [ NSFileManager defaultManager ];
	NSMutableArray      *files = [ NSMutableArray array ];
	NSArray<NSString *> *dirs  = [ @[ @"" ] arrayByAddingObjectsFromArray:[ NSArray arrayWithObjects:kLanguages
	                                                                                             count:6 ] ];
	for ( NSString *dir in dirs ) {
		NSString *from = [ fakk stringByAppendingPathComponent:dir ];
		for ( NSString *name in [ fm contentsOfDirectoryAtPath:from error:nil ] ) {
			const BOOL pak = [ name.pathExtension caseInsensitiveCompare:@"pk3" ] == NSOrderedSame;
			const BOOL cfg = dir.length == 0 && [ name caseInsensitiveCompare:@"default.cfg" ] == NSOrderedSame;
			if ( pak || cfg ) {
				[ files addObject:[ dir stringByAppendingPathComponent:name ] ];
			}
		}
	}
	return files;
}

static unsigned long long SizeOf( NSString *path )
{
	return [ [ NSFileManager defaultManager ] attributesOfItemAtPath:path error:nil ].fileSize;
}

/* Copies into Game.partial, then renames it to Game: a copy that is there is
   whole. Runs off the main thread; `copied` counts bytes for the window. */
static NSString *CopyGameFiles( NSString *fakk, NSArray<NSString *> *files, _Atomic unsigned long long *copied )
{
	NSFileManager *fm      = [ NSFileManager defaultManager ];
	NSString      *base    = CopyBase();
	NSString      *partial = [ base stringByAppendingString:@".partial" ];
	NSError       *error   = nil;

	[ fm removeItemAtPath:partial error:nil ];
	for ( NSString *file in files ) {
		NSString *to = [ [ partial stringByAppendingPathComponent:@BASEGAME ] stringByAppendingPathComponent:file ];
		if ( ![ fm createDirectoryAtPath:to.stringByDeletingLastPathComponent
		         withIntermediateDirectories:YES
		                          attributes:nil
		                               error:&error ] ||
		     ![ fm copyItemAtPath:[ fakk stringByAppendingPathComponent:file ] toPath:to error:&error ] ) {
			[ fm removeItemAtPath:partial error:nil ];
			return error.localizedDescription ?: @"The copy failed.";
		}
		atomic_fetch_add( copied, SizeOf( to ) );
	}
	[ fm removeItemAtPath:base error:nil ];
	if ( ![ fm moveItemAtPath:partial toPath:base error:&error ] ) {
		[ fm removeItemAtPath:partial error:nil ];
		return error.localizedDescription ?: @"The copy could not be finished.";
	}
	return nil;
}

static void StartAppKit( void )
{
	Sys_DisablePressAndHold(); /* no window restoration alert before the first-run windows */
	[ NSApplication sharedApplication ];
	[ NSApp setActivationPolicy:NSApplicationActivationPolicyRegular ];
	[ NSApp activateIgnoringOtherApps:YES ];
}

/* Copies with a small window showing progress; returns an error message or nil */
static NSString *CopyWithProgress( NSString *fakk )
{
	NSArray<NSString *> *files = NeededFilesIn( fakk );
	unsigned long long   total = 0;
	for ( NSString *file in files ) {
		total += SizeOf( [ fakk stringByAppendingPathComponent:file ] );
	}

	NSWindow *window = [ [ NSWindow alloc ] initWithContentRect:NSMakeRect( 0, 0, 460, 110 )
	                                                  styleMask:NSWindowStyleMaskTitled
	                                                    backing:NSBackingStoreBuffered
	                                                      defer:NO ];
	window.title                = @"Open-F.A.K.K.2";
	window.releasedWhenClosed   = NO;
	NSTextField *label          = [ NSTextField labelWithString:[ NSString stringWithFormat:@"Copying the game's files from\n%@", fakk ] ];
	label.frame                 = NSMakeRect( 20, 50, 420, 44 );
	label.lineBreakMode         = NSLineBreakByTruncatingMiddle;
	NSProgressIndicator *bar    = [ [ NSProgressIndicator alloc ] initWithFrame:NSMakeRect( 20, 20, 420, 20 ) ];
	bar.indeterminate           = NO;
	bar.minValue                = 0;
	bar.maxValue                = total > 0 ? (double)total : 1;
	[ window.contentView addSubview:label ];
	[ window.contentView addSubview:bar ];
	[ window center ];

	__block _Atomic unsigned long long copied = 0;
	__block _Atomic int                done   = 0;
	__block NSString                  *error  = nil;
	dispatch_async( dispatch_get_global_queue( QOS_CLASS_USER_INITIATED, 0 ), ^{
		error = CopyGameFiles( fakk, files, &copied );
		atomic_store( &done, 1 );
	} );

	NSModalSession session = [ NSApp beginModalSessionForWindow:window ];
	while ( !atomic_load( &done ) ) {
		bar.doubleValue = (double)atomic_load( &copied );
		[ NSApp runModalSession:session ];
		usleep( 20000 );
	}
	[ NSApp endModalSession:session ];
	[ window orderOut:nil ];
	return error;
}

static NSString *AskForInstallation( void )
{
	for ( ;; ) {
		NSOpenPanel *panel            = [ NSOpenPanel openPanel ];
		panel.canChooseDirectories    = YES;
		panel.canChooseFiles          = NO;
		panel.allowsMultipleSelection = NO;
		panel.title                   = @"Open-F.A.K.K.2";
		panel.message                 = @"Choose your Heavy Metal: F.A.K.K.2 installation, or its \"fakk\" folder (the "
		                                @"one with pak0.pk3). The game copies the files it needs into its own folder; "
		                                @"the installation is left as it is.";
		panel.prompt                  = @"Choose";
		if ( [ panel runModal ] != NSModalResponseOK || !panel.URL ) {
			return nil;
		}
		NSString *found = GameFolderIn( panel.URL.path );
		if ( found ) {
			return found;
		}
		NSAlert *alert        = [ [ NSAlert alloc ] init ];
		alert.messageText     = @"No game data in that folder";
		alert.informativeText = [ NSString stringWithFormat:@"%@ has no pak0.pk3, and no \"fakk\" folder with one.",
		                                                    panel.URL.path ];
		[ alert addButtonWithTitle:@"Choose Again" ];
		[ alert addButtonWithTitle:@"Quit" ];
		if ( [ alert runModal ] != NSAlertFirstButtonReturn ) {
			return nil;
		}
	}
}

/* what the first start tells the player also goes to the session log */
static void LogAlert( NSAlert *alert )
{
	Sys_LogFileWrite( [ NSString stringWithFormat:@"First start: %@\n%@\n", alert.messageText, alert.informativeText ].UTF8String );
}

/* Checks the installation; a damaged one is refused and an older one
   (without the 1.4 patches) is used only if the player says so. Returns the
   installation to copy, another one the player chose, or nil to quit. */
static NSString *ConfirmInstallation( NSString *install )
{
	while ( install ) {
		NSMutableArray<NSString *> *missing = [ NSMutableArray array ];
		NSString                   *problem = CheckInstallation( install, missing );
		NSAlert                    *alert   = [ [ NSAlert alloc ] init ];
		if ( problem ) {
			alert.alertStyle      = NSAlertStyleCritical;
			alert.messageText     = @"This installation cannot be used";
			alert.informativeText = [ NSString stringWithFormat:@"%@\n\n%@", install, problem ];
			[ alert addButtonWithTitle:@"Choose Another" ];
			[ alert addButtonWithTitle:@"Quit" ];
			LogAlert( alert );
			if ( [ alert runModal ] != NSAlertFirstButtonReturn ) {
				return nil;
			}
		} else if ( missing.count ) {
			alert.messageText     = @"This looks like an older version of the game";
			alert.informativeText = [ NSString
				stringWithFormat:@"%@\n\nIt has no %@. Open-F.A.K.K.2 is tested with version 1.4 of "
				                 @"F.A.K.K.2; an older version may differ in places, or not start.",
				                 install, [ missing componentsJoinedByString:@", " ] ];
			[ alert addButtonWithTitle:@"Use It Anyway" ];
			[ alert addButtonWithTitle:@"Choose Another" ];
			[ alert addButtonWithTitle:@"Quit" ];
			LogAlert( alert );
			const NSModalResponse answer = [ alert runModal ];
			if ( answer == NSAlertFirstButtonReturn ) {
				return install;
			}
			if ( answer != NSAlertSecondButtonReturn ) {
				return nil;
			}
		} else {
			return install;
		}
		install = AskForInstallation();
	}
	return nil;
}

static void Fail( NSString *title, NSString *text )
{
	NSAlert *alert        = [ [ NSAlert alloc ] init ];
	alert.alertStyle      = NSAlertStyleCritical;
	alert.messageText     = title;
	alert.informativeText = text;
	LogAlert( alert );
	[ alert runModal ];
	exit( 1 );
}

/* "+set fs_basepath <dir>" on the command line: the player chose the data */
static BOOL CommandLineSetsBasePath( int argc, char **argv )
{
	for ( int i = 1; i + 1 < argc; i++ ) {
		if ( !Q_stricmp( argv[ i ], "fs_basepath" ) && i > 0 &&
		     ( !Q_stricmp( argv[ i - 1 ], "+set" ) || !Q_stricmp( argv[ i - 1 ], "set" ) ) ) {
			return YES;
		}
	}
	return NO;
}

/*
=================
Sys_PrepareGameData

The game program only, before anything else starts. Without FAKK2_DATA_DIR,
a base path on the command line or the copy in Application Support, finds
an installation (or asks for one) and copies the files the game needs into
Application Support. AppKit is started for the window and the panel; SDL
must start its own application object, so the game then starts itself again
with the same arguments and finds the copy.
=================
*/
void Sys_PrepareGameData( int argc, char **argv )
{
	const char *env = getenv( "FAKK2_DATA_DIR" );
	if ( ( env && *env ) || getenv( "FAKK2_NO_DIALOGS" ) || CommandLineSetsBasePath( argc, argv ) ) {
		return;
	}
	@autoreleasepool {
		if ( IsGameFolder( CopyFakk() ) || !CopyBase() ) {
			return;
		}
		NSString *install = LocateInstallation();
		StartAppKit();
		if ( !install ) {
			install = AskForInstallation();
			if ( !install ) {
				exit( 0 );
			}
		}
		install = ConfirmInstallation( install );
		if ( !install ) {
			exit( 0 );
		}
		unsigned long long total = 0;
		for ( NSString *file in NeededFilesIn( install ) ) {
			total += SizeOf( [ install stringByAppendingPathComponent:file ] );
		}
		NSString *full = CheckFreeSpace( install, total );
		if ( full ) {
			Fail( @"Not enough disk space", full );
		}
		NSString *error = CopyWithProgress( install );
		if ( error ) {
			Fail( @"Could not copy the game's files",
			      [ NSString stringWithFormat:@"From %@\nto %@:\n\n%@", install, CopyFakk(), error ] );
		}
		NSUserDefaults *settings = [ [ NSUserDefaults alloc ] initWithSuiteName:kSettingsSuite ];
		[ settings setObject:install forKey:kGameDataPathKey ];
		[ settings synchronize ];
	}
	/* start again: SDL makes its own NSApplication, and this one is in its way */
	NSString *program = [ NSBundle mainBundle ].executablePath;
	execv( program ? program.fileSystemRepresentation : argv[ 0 ], argv );
	Fail( @"Could not restart", @"The game's files were copied. Start Open-F.A.K.K.2 again." );
}
