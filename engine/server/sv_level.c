/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Open-F.A.K.K.2 - the FAKK2 level lifecycle (chunks 4.5 to 4.7).
 *
 * FAKK2 is a single-player game run by a local server. Ritual's game module
 * (game/fgame/g_main.cpp) defines what the engine must do around it:
 *
 *   map <name>      a new game: load the module afresh (ge->Init), load the
 *                   map, ge->SpawnEntities (which creates the player when
 *                   maxclients is 1), connect the local client first-time
 *   gamemap <name>  the game's level exit (G_ExitLevel): the leaving level's
 *                   persistent data goes to save/current.spv
 *                   (ge->WritePersistant), the next level spawns and reads it
 *                   back (ge->ReadPersistant), the client reconnects
 *   restart         the level again from how it was entered (current.spv);
 *                   Level::PlayerRestart sends it when the player dies
 *   savegame <slot> [comment]
 *                   save/<slot>.sav from ge->WriteLevel, .spv the level's
 *                   entry data (a copy of current.spv), and .ssv, the
 *                   engine's own record
 *   loadgame <slot> the slot's map spawns as it did when saved (Ritual:
 *                   "That is necessary to get the baselines set up
 *                   identically"), the world links are cleared, then
 *                   ge->ReadLevel and the portal states; the slot's .spv
 *                   becomes current.spv, so restart goes back to the start
 *                   of that level (the retail save folder holds
 *                   config_current.spv beside the slots)
 *
 * The .ssv record, decoded from the nine retail saves (all 200 + 4 + 4n^2
 * bytes): u32 save time (time_t), u32 1750 in every retail file, char[64]
 * comment, char[64] map name, char[64] slot name, then the map's area count n
 * and its n x n area-portal state (CM_WritePortalState). The game's archived
 * events and timers hold absolute level times, so a load resumes the server
 * clock at the saved level's time, read from the .sav's Level object (less
 * the frame G_RunFrame adds in advance).
 *
 * The local client: fakkded has no network player, so client 0 is played by
 * the server itself (address type NA_BOT, nothing sent). Each server frame it
 * thinks with an idle command, or the next command of a replay (chunk 4.7):
 *
 *   replay_record <file>  writes every local command to <file>
 *   replay_stop           stops recording or playing
 *   replay_play <file>    feeds the recorded commands back, one per frame
 *   runframes <n>         runs n server frames now, independent of the clock
 *   statehash             a hash of every entity's state and the player's
 *                         state, for determinism checks
 *   sv_seed <n>           a fixed random seed for ge->Init and after a
 *                         load (0: the clock)
 *   reseed                restarts rand() from sv_seed, as a load does
 *   sv_manualframes 1     the clock runs no game frames; only runframes
 *                         does, so a scripted session is frame-exact
 */

#include "server.h"
#include "../fakkcompat/fakkcompat.h"

#include <math.h>
#include <stdlib.h>
#include <stddef.h>
#include <time.h>

cvar_t	*sv_seed;
cvar_t	*sv_localclient;
cvar_t	*sv_manualframes;

typedef enum {
	SPAWN_NEWGAME,
	SPAWN_TRANSITION,
	SPAWN_RESTART,
	SPAWN_LOADGAME
} spawnMode_t;

#define SSV_UNKNOWN_VALUE	1750	/* the second u32 of every retail .ssv */
#define SSV_STRING			64

typedef struct {
	fileHandle_t	recordFile;
	usercmd_t		*play;
	int				playCount;
	int				playNext;
	usercmd_t		last;
} replay_t;

static replay_t	sv_replay;

/*
==================
SV_SinglePlayer

FAKK2 has no game types; the game module's deathmatch cvar is the switch.
==================
*/
qboolean SV_SinglePlayer( void ) {
	return Cvar_VariableIntegerValue( "deathmatch" ) ? qfalse : qtrue;
}

/*
==================
SV_CheckGameError

The game catches its own errors (G_ExitWithError) and leaves the message in
ge->error_message; the engine checks after each call and drops the level.
==================
*/
void SV_CheckGameError( void ) {
	char	message[ MAX_STRING_CHARS ];

	if ( !ge ) {
		return;
	}
	// the game grows its entity count as it spawns (globals.num_entities)
	sv.gentities = ge->gentities;
	sv.gentitySize = ge->gentitySize;
	sv.num_entities = ge->num_entities;
	if ( !ge->error_message ) {
		return;
	}
	Q_strncpyz( message, ge->error_message, sizeof( message ) );
	ge->error_message = NULL;
	Com_Error( ERR_DROP, "Game Error: %s", message );
}

int FC_LevelTimeMsec( void ) {
	return svs.time;
}

/*
==================
SV_GetArchiveName

save/<base>.<extension>; a base with a path or a dot is reduced to its name.
==================
*/
void SV_GetArchiveName( const char *base, const char *extension, char *out, int size ) {
	char		name[ MAX_QPATH ];
	const char	*slash;

	slash = strrchr( base, '/' );
	if ( slash ) {
		base = slash + 1;
	}
	slash = strrchr( base, '\\' );
	if ( slash ) {
		base = slash + 1;
	}
	Q_strncpyz( name, base, sizeof( name ) );
	COM_StripExtension( name, name, sizeof( name ) );
	if ( !name[ 0 ] || strstr( name, ".." ) ) {
		Q_strncpyz( name, "invalid", sizeof( name ) );
	}
	Com_sprintf( out, size, "save/%s.%s", name, extension );
}

static const char *ArchivePath( const char *base, const char *extension ) {
	static char	path[ 2 ][ MAX_QPATH ];
	static int	which;

	which ^= 1;
	SV_GetArchiveName( base, extension, path[ which ], sizeof( path[ which ] ) );
	return path[ which ];
}

/*
==================
SV_UnlinkAllEntities

"The server will have cleared all of the world links before calling
ReadLevel" (Ritual, G_ReadLevel).
==================
*/
static void SV_UnlinkAllEntities( void ) {
	int i;

	for ( i = 0; i < sv.num_entities; i++ ) {
		gentity_t *ent = SV_GentityNum( i );

		if ( ent->linked ) {
			SV_UnlinkEntity( ent );
		}
	}
}

/*
==================
Local client
==================
*/
qboolean SV_IsLocalClient( const client_t *cl ) {
	return cl == svs.clients && cl->netchan.remoteAddress.type == NA_BOT;
}

static void SV_ConnectLocalClient( qboolean firstTime ) {
	client_t	*cl;
	const char	*denied;
	usercmd_t	cmd;

	if ( !sv_localclient->integer || svs.iNumClients < 1 ) {
		return;
	}
	cl = &svs.clients[ 0 ];
	if ( cl->state != CS_FREE && !SV_IsLocalClient( cl ) ) {
		return;		// a network player holds slot 0
	}

	// a new engine-side client when there is none; firstTime is the game's
	// to know: false keeps the client data a load restored ("if there is
	// already a body waiting for us (a loadgame), just take it",
	// G_ClientConnect), in a new process as in a running one
	if ( firstTime || cl->state == CS_FREE ) {
		Com_Memset( cl, 0, sizeof( *cl ) );
		cl->netchan.remoteAddress.type = NA_BOT;
		Q_strncpyz( cl->userinfo, "\\name\\Julie\\rate\\25000\\snaps\\20", sizeof( cl->userinfo ) );
		Q_strncpyz( cl->name, "Julie", sizeof( cl->name ) );
	}
	cl->state = CS_CONNECTED;
	cl->gentity = SV_GentityNum( 0 );
	SV_UserinfoChanged( cl );	// rate, snaps and name, as for any client

	denied = ge->ClientConnect( 0, firstTime );
	SV_CheckGameError();
	if ( denied ) {
		Com_Printf( "local client refused: %s\n", denied );
		cl->state = CS_FREE;
		return;
	}
	ge->ClientUserinfoChanged( cl->gentity, cl->userinfo );
	SV_CheckGameError();

	cl->state = CS_ACTIVE;
	cl->gentity->s.number = 0;
	Com_Memset( &cmd, 0, sizeof( cmd ) );
	cmd.serverTime = svs.time;
	cl->lastUsercmd = cmd;
	sv_replay.last = cmd;
	ge->ClientBegin( cl->gentity, &cmd );
	SV_CheckGameError();
}

/*
==================
SV_LocalClientThink

Once per server frame, before ge->RunFrame.
==================
*/
void SV_LocalClientThink( void ) {
	client_t	*cl;
	usercmd_t	cmd;

	if ( !svs.clients || !SV_IsLocalClient( &svs.clients[ 0 ] ) || svs.clients[ 0 ].state != CS_ACTIVE ) {
		return;
	}
	cl = &svs.clients[ 0 ];

	if ( sv_replay.play && sv_replay.playNext < sv_replay.playCount ) {
		cmd = sv_replay.play[ sv_replay.playNext++ ];
		if ( sv_replay.playNext == sv_replay.playCount ) {
			Com_Printf( "replay: finished after %i commands\n", sv_replay.playCount );
		}
	} else {
		// idle: keep the view, no movement or buttons
		cmd = sv_replay.last;
		cmd.buttons = 0;
		cmd.forwardmove = cmd.rightmove = cmd.upmove = 0;
	}
	cmd.serverTime = svs.time;
	cmd.msec = (byte)( 1000 / ( sv_fps->integer > 0 ? sv_fps->integer : 20 ) );
	sv_replay.last = cmd;

	if ( sv_replay.recordFile ) {
		FS_Printf( sv_replay.recordFile, "%i %i %i %i %i %i %i %i\n", cmd.buttons, cmd.weapon,
			cmd.angles[ 0 ], cmd.angles[ 1 ], cmd.angles[ 2 ], cmd.forwardmove, cmd.rightmove, cmd.upmove );
	}

	SV_ClientThink( cl, &cmd );
}

/*
==================
SV_RunGameFrame

One fixed server frame.
==================
*/
static void SV_RunGameFrame( void ) {
	int			frameMsec = 1000 / ( sv_fps->integer > 0 ? sv_fps->integer : 20 );
	const char	*text;
	char		line[ MAX_STRING_CHARS ];

	svs.time += frameMsec;
	SV_LocalClientThink();
	ge->RunFrame( svs.time, frameMsec );
	SV_CheckGameError();

	// snapshots as SV_Frame builds them: building one marks SVF_SENDONCE
	// entities SVF_SENT, which is when the game removes them (fx_sparkhits
	// piled up on homes2evil without it)
	SV_SendClientMessages();

	// console text the game sent runs before the next frame, as it would
	// on a running server; the rest of a test script waits behind it
	text = FC_TakeGameCommands();
	while ( text[ 0 ] ) {
		const char	*end = strchr( text, '\n' );
		int			len = end ? (int)( end - text ) : (int)strlen( text );

		Q_strncpyz( line, text, len + 1 < (int)sizeof( line ) ? len + 1 : (int)sizeof( line ) );
		Cmd_ExecuteString( line );
		text += len + ( end ? 1 : 0 );
	}
}

/*
==================
SV_SavedLevelTime

The level time stored in a .sav's Level object (framenum, then inttime), or
-1. The archive is untyped: u32 "FAKK", u32 version, string info, i32 class
pointer count, i32 api version, i32 savegame version, the events, then the
global objects in fixed order (engine/formats save.h).
==================
*/
int FC_SavedLevelTime( const char *qpath );

/*
==================
SV_WriteServerSave / SV_ReadServerSave

The .ssv record (see the top of this file).
==================
*/
static qboolean SV_WriteServerSave( const char *base, const char *comment ) {
	fileHandle_t	f;
	char			text[ SSV_STRING ];
	int				value;

	f = FS_FOpenFileWrite_HomeData( ArchivePath( base, "ssv" ) );
	if ( !f ) {
		return qfalse;
	}
	value = (int)time( NULL );
	FS_Write( &value, sizeof( value ), f );
	value = SSV_UNKNOWN_VALUE;
	FS_Write( &value, sizeof( value ), f );

	Com_Memset( text, 0, sizeof( text ) );
	Q_strncpyz( text, comment, sizeof( text ) );
	FS_Write( text, sizeof( text ), f );
	Com_Memset( text, 0, sizeof( text ) );
	Q_strncpyz( text, svs.mapName, sizeof( text ) );
	FS_Write( text, sizeof( text ), f );
	Com_Memset( text, 0, sizeof( text ) );
	Q_strncpyz( text, base, sizeof( text ) );
	FS_Write( text, sizeof( text ), f );

	CM_WritePortalState( f );
	FS_FCloseFile( f );
	return qtrue;
}

/* Reads the record's map name; with readPortals, also restores the portals. */
static qboolean SV_ReadServerSave( const char *base, char *mapName, int mapNameSize, qboolean readPortals ) {
	fileHandle_t	f;
	int				header[ 2 ];
	char			text[ 3 ][ SSV_STRING ];

	FS_FOpenFileRead( ArchivePath( base, "ssv" ), &f, qtrue, qtrue );
	if ( !f ) {
		return qfalse;
	}
	if ( FS_Read( header, sizeof( header ), f ) != sizeof( header ) || FS_Read( text, sizeof( text ), f ) != sizeof( text ) ) {
		FS_FCloseFile( f );
		return qfalse;
	}
	text[ 1 ][ SSV_STRING - 1 ] = 0;
	if ( mapName ) {
		Q_strncpyz( mapName, text[ 1 ], mapNameSize );
	}
	if ( readPortals ) {
		CM_ReadPortalState( f );
	}
	FS_FCloseFile( f );
	return text[ 1 ][ 0 ] != 0;
}

static qboolean ArchiveExists( const char *base, const char *extension ) {
	return FS_ReadFile( ArchivePath( base, extension ), NULL ) > 0;
}

/* save/<from>.<extension> to save/<to>.<extension>; false if absent. */
static qboolean CopyArchive( const char *from, const char *to, const char *extension ) {
	void	*data;
	long	length;
	char	source[ MAX_QPATH ];

	Q_strncpyz( source, ArchivePath( from, extension ), sizeof( source ) );
	length = FS_ReadFile( source, &data );
	if ( length <= 0 || !data ) {
		return qfalse;
	}
	FS_WriteFile( ArchivePath( to, extension ), data, (int)length );
	FS_FreeFile( data );
	return qtrue;
}

/*
==================
SV_SpawnLevel
==================
*/
extern void SV_Startup( void );

static void SV_ReplayStop( void );

static qboolean SV_SpawnLevel( const char *server, spawnMode_t mode, const char *slot ) {
	char		mapname[ MAX_QPATH ];
	char		filename[ MAX_QPATH ];
	char		systemInfo[ MAX_INFO_STRING ];
	const char	*spawnpos;
	int			checksum;
	int			i;
	int			startTime;
	playerState_t	*gameClients;
	int			gameClientSize;

	Com_Printf( "------ Server Initialization ------\n" );
	Com_Printf( "Server: %s\n", server );

	spawnpos = strchr( server, '$' );
	Q_strncpyz( mapname, server, spawnpos ? (int)( spawnpos - server ) + 1 : (int)sizeof( mapname ) );
	Com_sprintf( filename, sizeof( filename ), "maps/%s.bsp", mapname );
	if ( FS_ReadFile( filename, NULL ) <= 0 ) {
		Com_Printf( "Can't find map %s\n", filename );
		return qfalse;
	}

	if ( !svs.initialized ) {
		SV_Startup();
	}

	// a replay belongs to one game: a new or loaded game ends it (a level
	// change does not)
	if ( mode == SPAWN_NEWGAME || mode == SPAWN_LOADGAME ) {
		SV_ReplayStop();
	}

	// the leaving level's persistent data, for the next one and for restart
	if ( mode == SPAWN_TRANSITION && ge && sv.state == SS_GAME ) {
		ge->WritePersistant( ArchivePath( "current", "spv" ) );
		SV_CheckGameError();
	}

	// a new game, or a loaded one, starts from a fresh game module
	if ( mode == SPAWN_NEWGAME || mode == SPAWN_LOADGAME ) {
		SV_ShutdownGameProgs();
	} else if ( ge ) {
		// free the old level's entities while the world they link to exists
		ge->Cleanup();
		SV_CheckGameError();
	}

	// a level change keeps the local client; it reconnects below
	if ( svs.clients && svs.clients[ 0 ].state > CS_FREE && SV_IsLocalClient( &svs.clients[ 0 ] ) ) {
		svs.clients[ 0 ].state = CS_CONNECTED;
	}

	gameClients = sv.gameClients;
	gameClientSize = sv.gameClientSize;

#ifndef DEDICATED
	// the game itself (phase 6): CL_MapLoading connects the local client to
	// this server, and the client's hunk users (cgame, the renderer's world)
	// let go before the hunk is cleared; they start again from the gamestate
	CL_MapLoading( qtrue, mapname );
	CL_ShutdownAll( qfalse );
#endif

	Hunk_Clear();
	FC_ClearModels();
	CM_LoadMap( filename, qfalse, &checksum );
	Cvar_Set( "sv_mapChecksum", va( "%i", checksum ) );
	Cvar_Set( "mapname", mapname );
	Q_strncpyz( svs.mapName, mapname, sizeof( svs.mapName ) );
	Q_strncpyz( svs.rawServerName, server, sizeof( svs.rawServerName ) );

	svs.snapshotEntities = Hunk_Alloc( sizeof( entityState_t ) * svs.numSnapshotEntities, h_dontcare );
	svs.nextSnapshotEntities = 0;

	SV_ClearServer();
	if ( ge ) {
		// the game module stays: its entity and client arrays are unchanged
		sv.gentities = ge->gentities;
		sv.gentitySize = ge->gentitySize;
		sv.num_entities = ge->num_entities;
		sv.gameClients = gameClients;
		sv.gameClientSize = gameClientSize;
	}
	for ( i = 0; i < MAX_CONFIGSTRINGS; i++ ) {
		sv.configstrings[ i ] = CopyString( "" );
	}
	sv.state = SS_LOADING;
	sv.serverId = com_frameTime;
	sv.restartedServerId = sv.serverId;
	Cvar_Set( "sv_serverid", va( "%i", sv.serverId ) );
	svs.snapFlagServerBit ^= SNAPFLAG_SERVERCOUNT;

	CM_ResetAreaPortals();
	SV_ClearWorld();

	// a load resumes the saved level's clock
	if ( mode == SPAWN_LOADGAME ) {
		// G_RunFrame leaves the level clock one frame ahead of the time it
		// was given ("so that events that occur before we think again are
		// automatically on the next frame"), so the server resumes a frame
		// before the archived time
		startTime = FC_SavedLevelTime( ArchivePath( slot, "sav" ) );
		if ( startTime >= 0 ) {
			startTime -= 1000 / ( sv_fps->integer > 0 ? sv_fps->integer : 20 );
			svs.time = startTime > 0 ? startTime : 0;
		}
	}

	if ( !ge ) {
		SV_InitGameProgs();
	}

	ge->SpawnEntities( server, CM_EntityString(), svs.time );
	SV_CheckGameError();

	switch ( mode ) {
	case SPAWN_TRANSITION:
	case SPAWN_RESTART:
		if ( ArchiveExists( "current", "spv" ) ) {
			ge->ReadPersistant( ArchivePath( "current", "spv" ) );
			SV_CheckGameError();
		}
		break;

	case SPAWN_LOADGAME:
		SV_UnlinkAllEntities();
		sv.readingLevel = qtrue;
		if ( !ge->ReadLevel( ArchivePath( slot, "sav" ) ) ) {
			sv.readingLevel = qfalse;
			SV_CheckGameError();
			Com_Error( ERR_DROP, "loadgame %s: the level archive could not be read", slot );
		}
		sv.readingLevel = qfalse;
		SV_CheckGameError();
		SV_ReadServerSave( slot, NULL, 0, qtrue );
		// the slot's .spv is the persistent data the level was entered with,
		// for restart; the level archive already holds the player as saved
		CopyArchive( slot, "current", "spv" );
		break;

	default:
		break;
	}

	// the entry state restart goes back to (transitions wrote it already,
	// a load copied the slot's)
	if ( mode == SPAWN_NEWGAME ) {
		ge->WritePersistant( ArchivePath( "current", "spv" ) );
		SV_CheckGameError();
	}

	// run a few frames to allow everything to settle (not after a load: the
	// saved level is already settled)
	if ( mode != SPAWN_LOADGAME ) {
		for ( i = 0; i < 3; i++ ) {
			int frameMsec = 1000 / ( sv_fps->integer > 0 ? sv_fps->integer : 20 );

			svs.time += frameMsec;
			ge->RunFrame( svs.time, frameMsec );
			SV_CheckGameError();
		}
	}

	SV_CreateBaseline();

	Q_strncpyz( systemInfo, Cvar_InfoString_Big( CVAR_SYSTEMINFO ), sizeof( systemInfo ) );
	cvar_modifiedFlags &= ~CVAR_SYSTEMINFO;
	SV_SetConfigstring( CS_SYSTEMINFO, systemInfo );
	SV_SetConfigstring( CS_SERVERINFO, Cvar_InfoString( CVAR_SERVERINFO ) );
	cvar_modifiedFlags &= ~CVAR_SERVERINFO;

	sv.state = SS_GAME;
	sv.timeResidual = 0;

	// network clients get the new gamestate on their next packet (slot 0
	// too, unless it is the engine's own local client, connected below:
	// the game's loopback client lives there)
	for ( i = 0; i < svs.iNumClients; i++ ) {
		if ( svs.clients[ i ].state >= CS_CONNECTED && !SV_IsLocalClient( &svs.clients[ i ] ) ) {
			const char *denied = ge->ClientConnect( i, qfalse );

			SV_CheckGameError();
			if ( denied ) {
				SV_DropClient( &svs.clients[ i ], denied );
			} else {
				svs.clients[ i ].state = CS_CONNECTED;
			}
		}
	}

	SV_ConnectLocalClient( mode == SPAWN_NEWGAME ? qtrue : qfalse );

	// saves hold no random state (nor did retail's): with a fixed seed the
	// game's rand() restarts from it once a loaded level is ready, as
	// "reseed" does in a run that was not interrupted (suite T4.5)
	if ( mode == SPAWN_LOADGAME && sv_seed->integer ) {
		srand( (unsigned)sv_seed->integer );
	}

	Q_strncpyz( svs.gameName, "current", sizeof( svs.gameName ) );
	Com_Printf( "------ Server Initialization Complete ------\n" );
	return qtrue;
}

/*
==================
SV_SpawnServer

The interface other code uses: a new game unless loading or restarting.
==================
*/
void SV_SpawnServer( const char *server, qboolean loadgame, qboolean restart, qboolean bTransition ) {
	spawnMode_t mode = SPAWN_NEWGAME;

	if ( restart ) {
		mode = SPAWN_RESTART;
	} else if ( bTransition ) {
		mode = SPAWN_TRANSITION;
	} else if ( loadgame ) {
		mode = SPAWN_LOADGAME;
	}
	SV_SpawnLevel( server, mode, server );
}

/*
==================
Commands
==================
*/
static void SV_Map_f( void ) {
	if ( Cmd_Argc() < 2 ) {
		Com_Printf( "usage: map <mapname>[$spawnpoint]\n" );
		return;
	}
	// a new game: no persistent data carries over
	FS_Remove_HomeData( ArchivePath( "current", "spv" ) );
	SV_SpawnLevel( Cmd_Argv( 1 ), SPAWN_NEWGAME, NULL );
}

static void SV_GameMap_f( void ) {
	qboolean spawned;

	if ( Cmd_Argc() < 2 ) {
		Com_Printf( "usage: gamemap <mapname>[$spawnpoint]\n" );
		return;
	}
	if ( !com_sv_running->integer || !ge ) {
		spawned = SV_SpawnLevel( Cmd_Argv( 1 ), SPAWN_NEWGAME, NULL );
	} else {
		spawned = SV_SpawnLevel( Cmd_Argv( 1 ), SPAWN_TRANSITION, NULL );
	}
	// retail's SV_GameMap auto-saved every level a game moves to, unless
	// dedicated: it queued "wait 1500; pause ; autosavegame ; pause" (the
	// pauses froze the level while retail wrote it; the port's save is one
	// synchronous call, and toggling pause would unpause a paused player)
	if ( spawned && !com_dedicated->integer ) {
		Cbuf_AddText( "wait 1500; autosavegame\n" );
	}
}

static void SV_Restart_f( void ) {
	char server[ MAX_QPATH ];

	if ( !com_sv_running->integer || !svs.rawServerName[ 0 ] ) {
		Com_Printf( "Server is not running.\n" );
		return;
	}
	Q_strncpyz( server, svs.rawServerName, sizeof( server ) );
	SV_SpawnLevel( server, SPAWN_RESTART, NULL );
}

static void SV_Savegame_f( void ) {
	char		slot[ MAX_QPATH ];
	const char	*comment;

	if ( !com_sv_running->integer || sv.state != SS_GAME || !ge ) {
		Com_Printf( "You must be in a game to save.\n" );
		return;
	}
	if ( Cmd_Argc() > 1 ) {
		Q_strncpyz( slot, Cmd_Argv( 1 ), sizeof( slot ) );
	} else {
		// Open-F.A.K.K.2: a plain savegame (the menu's Save Game, F2) is a new
		// slot named as retail's are, <map><4 digits> (homes10001), not quick
		int n;

		for ( n = 0; n < 10000; n++ ) {
			Com_sprintf( slot, sizeof( slot ), "%s%04d", svs.mapName, n );
			if ( !ArchiveExists( slot, "ssv" ) ) {
				break;
			}
		}
	}
	// retail's comment is the level's title ("Eden Homes")
	comment = Cmd_Argc() > 2 ? Cmd_ArgsFrom( 2 ) : NULL;
	if ( !comment ) {
		const char *title = sv.configstrings[ CS_NAME ];

		comment = title && title[ 0 ] ? title : svs.mapName;
	}

	ge->WriteLevel( ArchivePath( slot, "sav" ), qfalse );
	SV_CheckGameError();
	// with the level, the persistent data it was entered with (restart's)
	if ( !CopyArchive( "current", slot, "spv" ) ) {
		ge->WritePersistant( ArchivePath( slot, "spv" ) );
		SV_CheckGameError();
	}
	if ( !SV_WriteServerSave( slot, comment ) ) {
		Com_Printf( "savegame %s: could not write %s\n", slot, ArchivePath( slot, "ssv" ) );
		return;
	}
	Com_Printf( "Saved %s (%s)\n", slot, svs.mapName );
	// Open-F.A.K.K.2 (BUG-007): retail's save/<slot>.tga, the picture the
	// load/save menu shows; the client draws it (SCR_SaveShot)
	if ( !com_dedicated->integer ) {
		Cbuf_ExecuteText( EXEC_APPEND, va( "saveshot %s 256 256\n", ArchivePath( slot, "tga" ) ) );
	}
	// Open-F.A.K.K.2: say so on screen (retail printed "Saving game..." to
	// the console only, which the game does not show)
	PF_centerprintf( SV_GentityNum( 0 ), "Game Saved" );
}

static void SV_Autosavegame_f( void ) {
	// takes no arguments in retail: always a new slot
	Cmd_TokenizeString( "savegame" );
	SV_Savegame_f();
}

static void SV_Loadgame_f( void ) {
	char slot[ MAX_QPATH ];
	char mapname[ MAX_QPATH ];

	Q_strncpyz( slot, Cmd_Argc() > 1 ? Cmd_Argv( 1 ) : "quick", sizeof( slot ) );
	if ( !SV_ReadServerSave( slot, mapname, sizeof( mapname ), qfalse ) ) {
		Com_Printf( "loadgame %s: no saved game %s\n", slot, ArchivePath( slot, "ssv" ) );
		return;
	}
	if ( !ArchiveExists( slot, "sav" ) ) {
		Com_Printf( "loadgame %s: no level archive %s\n", slot, ArchivePath( slot, "sav" ) );
		return;
	}
	// refuse what the game could not read before the running level is gone
	// (audit A4.3): the archive's magic, versions and every object frame
	{
		char why[ 256 ];

		if ( !FC_CheckLevelArchive( ArchivePath( slot, "sav" ), why, sizeof( why ) ) ) {
			Com_Printf( "loadgame %s: refused: %s\n", slot, why );
			return;
		}
	}
	if ( SV_SpawnLevel( mapname, SPAWN_LOADGAME, slot ) ) {
		Com_Printf( "Loaded %s (%s)\n", slot, mapname );
	}
}

static void SV_ReplayStop( void ) {
	if ( sv_replay.recordFile ) {
		FS_FCloseFile( sv_replay.recordFile );
		sv_replay.recordFile = 0;
	}
	if ( sv_replay.play ) {
		Z_Free( sv_replay.play );
		sv_replay.play = NULL;
	}
	sv_replay.playCount = sv_replay.playNext = 0;
}

static void SV_ReplayRecord_f( void ) {
	if ( Cmd_Argc() < 2 ) {
		Com_Printf( "usage: replay_record <file>\n" );
		return;
	}
	SV_ReplayStop();
	sv_replay.recordFile = FS_FOpenFileWrite_HomeData( Cmd_Argv( 1 ) );
	if ( !sv_replay.recordFile ) {
		Com_Printf( "replay_record: could not open %s\n", Cmd_Argv( 1 ) );
	}
}

static void SV_ReplayStop_f( void ) {
	SV_ReplayStop();
}

/* A replay file: one command per line, "buttons weapon pitch yaw roll
 * forward right up" (the angles as usercmd_t shorts). */
static void SV_ReplayPlay_f( void ) {
	char		*text;
	char		*p;
	long		length;
	int			count;
	int			values[ 8 ];
	int			i;

	if ( Cmd_Argc() < 2 ) {
		Com_Printf( "usage: replay_play <file>\n" );
		return;
	}
	SV_ReplayStop();
	length = FS_ReadFile( Cmd_Argv( 1 ), (void **)&text );
	if ( length < 0 || !text ) {
		Com_Printf( "replay_play: no file %s\n", Cmd_Argv( 1 ) );
		return;
	}

	count = 0;
	for ( p = text; *p; p++ ) {
		count += *p == '\n';
	}
	sv_replay.play = Z_Malloc( ( count + 1 ) * (int)sizeof( usercmd_t ) );

	p = text;
	while ( sv_replay.playCount <= count ) {
		for ( i = 0; i < 8; i++ ) {
			const char *token = COM_ParseExt( &p, i == 0 );

			if ( !token[ 0 ] ) {
				break;
			}
			values[ i ] = atoi( token );
		}
		if ( i < 8 ) {
			break;
		}
		{
			usercmd_t *cmd = &sv_replay.play[ sv_replay.playCount++ ];

			Com_Memset( cmd, 0, sizeof( *cmd ) );
			cmd->buttons = (byte)values[ 0 ];
			cmd->weapon = (byte)values[ 1 ];
			cmd->angles[ 0 ] = (short)values[ 2 ];
			cmd->angles[ 1 ] = (short)values[ 3 ];
			cmd->angles[ 2 ] = (short)values[ 4 ];
			cmd->forwardmove = (signed char)values[ 5 ];
			cmd->rightmove = (signed char)values[ 6 ];
			cmd->upmove = (signed char)values[ 7 ];
		}
	}
	FS_FreeFile( text );
	Com_Printf( "replay: %i commands from %s\n", sv_replay.playCount, Cmd_Argv( 1 ) );
}

static void SV_RunFrames_f( void ) {
	int n, i;

	if ( Cmd_Argc() < 2 ) {
		Com_Printf( "usage: runframes <count>\n" );
		return;
	}
	if ( sv.state != SS_GAME || !ge ) {
		Com_Printf( "runframes: no level is running\n" );
		return;
	}
	n = atoi( Cmd_Argv( 1 ) );
	{
		int start = Sys_Milliseconds();
		int longest = 0;

		for ( i = 0; i < n; i++ ) {
			int before = Sys_Milliseconds();

			SV_RunGameFrame();
			if ( Sys_Milliseconds() - before > longest ) {
				longest = Sys_Milliseconds() - before;
			}
		}
		// frame times for audit A4.5 (a developer line: timings differ per run)
		Com_DPrintf( "runframes %i frames in %i ms, longest %i ms\n", n, Sys_Milliseconds() - start, longest );
	}
	sv.timeResidual = 0;
}

/* FNV-1a, 32 bits */
static unsigned int Hash( unsigned int h, const void *data, size_t size ) {
	const byte *p = (const byte *)data;
	size_t		i;

	for ( i = 0; i < size; i++ ) {
		h ^= p[ i ];
		h *= 16777619u;
	}
	return h;
}

/* Configstring indexes depend on the order names were registered, which a
 * load changes; the hash takes the name an index stands for instead. */
static unsigned int HashIndexName( unsigned int h, int base, int index, int max ) {
	const char *name = ( index > 0 && index < max ) ? sv.configstrings[ base + index ] : "";

	return Hash( h, name ? name : "", name ? strlen( name ) + 1 : 1 );
}

/* Floats are compared at a resolution far finer than anything the game
 * shows (1/100 unit for positions, 1/1000 for angles and quaternions), so
 * rounding noise from a different path to the same state, such as
 * -8e-14 against -7.8e-14 in a head controller after a load, hashes alike. */
static void Quantize( float *v, int n, float scale ) {
	int i;

	for ( i = 0; i < n; i++ ) {
		float q = (float)floor( v[ i ] * scale + 0.5f ) / scale;

		v[ i ] = q == 0.0f ? 0.0f : q;	/* no -0 */
	}
}

static void QuantizeTrajectory( trajectory_t *t ) {
	Quantize( t->trBase, 3, 100.0f );
	Quantize( t->trDelta, 3, 100.0f );
}

/* An entity's state as the hash sees it: the fields after renderfx
 * (bindparent, quat, mat) are "not sent over", and Ritual's save code does not
 * archive bindparent, so a load leaves it unset; they are left out. */
static unsigned int HashEntityState( unsigned int h, const entityState_t *in ) {
	entityState_t s = *in;

	s.modelindex = 0;
	s.loopSound = 0;
	QuantizeTrajectory( &s.pos );
	QuantizeTrajectory( &s.apos );
	Quantize( s.netorigin, 3, 100.0f );
	Quantize( s.origin, 3, 100.0f );
	Quantize( s.origin2, 3, 100.0f );
	Quantize( s.netangles, 3, 1000.0f );
	Quantize( s.angles, 3, 1000.0f );
	Quantize( &s.loopSoundVolume, 1, 1000.0f );
	Quantize( &s.loopSoundMinDist, 1, 100.0f );
	Quantize( s.attach_offset, 3, 100.0f );
	Quantize( &s.bone_angles[ 0 ][ 0 ], 3 * NUM_BONE_CONTROLLERS, 1000.0f );
	Quantize( &s.bone_quat[ 0 ][ 0 ], 4 * NUM_BONE_CONTROLLERS, 1000.0f );
	Quantize( &s.scale, 1, 1000.0f );
	Quantize( &s.alpha, 1, 1000.0f );
	h = Hash( h, &s, offsetof( entityState_t, bindparent ) );
	h = HashIndexName( h, CS_MODELS, in->modelindex, MAX_MODELS );
	return HashIndexName( h, CS_SOUNDS, in->loopSound, MAX_SOUNDS );
}

/* The player's state without its pointer (groundTrace.ent), item and ammo
 * names in place of their indexes. */
static unsigned int HashPlayerState( unsigned int h, const playerState_t *in ) {
	playerState_t	ps = *in;
	int				i;

	ps.groundTrace.ent = NULL;
	// the base the client's command angles are added to: a load re-bases it
	// on the reconnecting client's zeroed angles (G_ClientBegin), with the
	// same view angles, which are hashed
	Com_Memset( ps.delta_angles, 0, sizeof( ps.delta_angles ) );
	Com_Memset( ps.inventory_name_index, 0, sizeof( ps.inventory_name_index ) );
	Com_Memset( ps.ammo_name_index, 0, sizeof( ps.ammo_name_index ) );
	Quantize( ps.origin, 3, 100.0f );
	Quantize( ps.velocity, 3, 100.0f );
	Quantize( ps.falldir, 3, 1000.0f );
	Quantize( &ps.groundTrace.fraction, 1, 1000.0f );
	Quantize( ps.groundTrace.endpos, 3, 100.0f );
	Quantize( ps.groundTrace.plane.normal, 3, 1000.0f );
	Quantize( &ps.groundTrace.plane.dist, 1, 100.0f );
	Quantize( ps.viewangles, 3, 1000.0f );
	Quantize( &ps.music_volume, 1, 1000.0f );
	Quantize( &ps.music_volume_fade_time, 1, 1000.0f );
	Quantize( &ps.reverb_level, 1, 1000.0f );
	Quantize( ps.blend, 4, 1000.0f );
	Quantize( &ps.fov, 1, 1000.0f );
	Quantize( ps.camera_origin, 3, 100.0f );
	Quantize( ps.camera_angles, 3, 1000.0f );
	Quantize( &ps.camera_time, 1, 1000.0f );
	Quantize( ps.camera_offset, 3, 1000.0f );
	Quantize( ps.damage_angles, 3, 1000.0f );
	h = Hash( h, &ps, sizeof( ps ) );
	for ( i = 0; i < MAX_INVENTORY; i++ ) {
		h = HashIndexName( h, CS_ITEMS, in->inventory_name_index[ i ], MAX_CLIENT_ITEMS );
	}
	for ( i = 0; i < MAX_AMMO; i++ ) {
		h = HashIndexName( h, CS_ITEMS, in->ammo_name_index[ i ], MAX_CLIENT_ITEMS );
	}
	return h;
}

/* An entity's collision fields, positions quantized like its state. */
static unsigned int HashCollision( unsigned int h, const gentity_t *ent ) {
	vec3_t v[ 4 ];

	VectorCopy( ent->currentOrigin, v[ 0 ] );
	VectorCopy( ent->currentAngles, v[ 1 ] );
	VectorCopy( ent->mins, v[ 2 ] );
	VectorCopy( ent->maxs, v[ 3 ] );
	Quantize( v[ 0 ], 3, 100.0f );
	Quantize( v[ 1 ], 3, 1000.0f );
	Quantize( v[ 2 ], 6, 100.0f );
	h = Hash( h, v, sizeof( v ) );
	h = Hash( h, &ent->contents, sizeof( ent->contents ) );
	h = Hash( h, &ent->svFlags, sizeof( ent->svFlags ) );
	h = Hash( h, &ent->solid, sizeof( ent->solid ) );
	return Hash( h, &ent->linked, sizeof( ent->linked ) );
}

/*
==================
SV_StateHash

Every entity in use (its entityState_t and the collision fields the server
reads) and client 0's playerState_t, pointers left out.
==================
*/
static unsigned int SV_StateHash( int *numEntities ) {
	unsigned int	h = 2166136261u;
	int				i, count = 0;

	for ( i = 0; i < sv.num_entities; i++ ) {
		const gentity_t *ent = SV_GentityNum( i );

		if ( !ent->inuse ) {
			continue;
		}
		count++;
		h = Hash( h, &i, sizeof( i ) );
		h = HashEntityState( h, &ent->s );
		h = HashCollision( h, ent );
	}
	if ( sv.gameClients ) {
		h = HashPlayerState( h, SV_GameClientNum( 0 ) );
	}
	if ( numEntities ) {
		*numEntities = count;
	}
	return h;
}

/* "statehash verbose": one line per entity and per state part, to find what
 * differs between two runs. */
static void SV_StateHashVerbose( void ) {
	int i;

	for ( i = 0; i < sv.num_entities; i++ ) {
		const gentity_t	*ent = SV_GentityNum( i );
		unsigned int	hs, hc;

		if ( !ent->inuse ) {
			continue;
		}
		hs = HashEntityState( 2166136261u, &ent->s );
		hc = HashCollision( 2166136261u, ent );
		Com_Printf( "stateentity %i name %s model %i state %08x collision %08x origin %.3f %.3f %.3f anim %i frame %i"
			" linked %i contents %i svflags %i solid %i size %.2f %.2f %.2f %.2f %.2f %.2f angles %.3f %.3f %.3f loop %i %s\n", i,
			sv.configstrings[ CS_MODELS + ent->s.modelindex ], ent->s.modelindex, hs, hc, ent->currentOrigin[ 0 ], ent->currentOrigin[ 1 ], ent->currentOrigin[ 2 ],
			ent->s.anim, ent->s.frame, ent->linked, ent->contents, ent->svFlags, ent->solid,
			ent->mins[ 0 ], ent->mins[ 1 ], ent->mins[ 2 ], ent->maxs[ 0 ], ent->maxs[ 1 ], ent->maxs[ 2 ],
			ent->currentAngles[ 0 ], ent->currentAngles[ 1 ], ent->currentAngles[ 2 ], ent->s.loopSound,
			ent->s.loopSound > 0 && ent->s.loopSound < MAX_SOUNDS ? sv.configstrings[ CS_SOUNDS + ent->s.loopSound ] : "" );
	}
	if ( Cmd_Argc() > 2 ) {
		const gentity_t	*ent = SV_GentityNum( atoi( Cmd_Argv( 2 ) ) );
		const byte		*p = (const byte *)&ent->s;
		size_t			off;

		for ( off = 0; off < sizeof( ent->s ); off += 4 ) {
			Com_Printf( "statebytes %04x %02x%02x%02x%02x\n", (unsigned)off, p[ off ], p[ off + 1 ], p[ off + 2 ], p[ off + 3 ] );
		}
	}
	if ( sv.gameClients ) {
		playerState_t	ps = *SV_GameClientNum( 0 );
		const byte		*p = (const byte *)&ps;
		size_t			off;

		ps.groundTrace.ent = NULL;
		for ( off = 0; off < sizeof( ps ); off += 64 ) {
			size_t n = sizeof( ps ) - off < 64 ? sizeof( ps ) - off : 64;
			Com_Printf( "stateplayer %04x %08x\n", (unsigned)off, Hash( 2166136261u, p + off, n ) );
		}
		for ( off = 0; off + 4 <= sizeof( ps ); off += 4 ) {
			Com_Printf( "playerbytes %04x %02x%02x%02x%02x\n", (unsigned)off, p[ off ], p[ off + 1 ], p[ off + 2 ], p[ off + 3 ] );
		}
	}
}

static void SV_StateHash_f( void ) {
	int				count = 0;
	unsigned int	h;
	const playerState_t *ps;

	if ( sv.state != SS_GAME || !ge ) {
		Com_Printf( "statehash: no level is running\n" );
		return;
	}
	if ( !Q_stricmp( Cmd_Argv( 1 ), "verbose" ) ) {
		SV_StateHashVerbose();
	}
	h = SV_StateHash( &count );
	ps = sv.gameClients ? SV_GameClientNum( 0 ) : NULL;
	Com_Printf( "statehash %08x entities %i time %i map %s", h, count, svs.time, svs.mapName );
	if ( ps ) {
		int i;

		Com_Printf( " player %.2f %.2f %.2f health %i", ps->origin[ 0 ], ps->origin[ 1 ], ps->origin[ 2 ], ps->stats[ 0 ] );
		Com_Printf( " inventory" );
		for ( i = 0; i < MAX_INVENTORY; i++ ) {
			int index = ps->inventory_name_index[ i ];

			if ( index > 0 && index < MAX_CLIENT_ITEMS && sv.configstrings[ CS_ITEMS + index ][ 0 ] ) {
				Com_Printf( " %s", sv.configstrings[ CS_ITEMS + index ] );
			}
		}
	}
	Com_Printf( "\n" );
}

/*
==================
SV_Reseed_f

The game module's rand() is the C library's, shared with the engine on every
platform this project builds (one C runtime per process), so seeding here
seeds the game.
==================
*/
static void SV_Reseed_f( void ) {
	srand( (unsigned)sv_seed->integer );
}

/*
==================
SV_AddLevelCommands
==================
*/
void SV_AddLevelCommands( void ) {
	sv_seed = Cvar_Get( "sv_seed", "0", CVAR_TEMP );
	// the headless server plays a local client of its own; the game has a
	// real one, which must be the only one to begin, after the level's
	// scripts have started (they wait for it: waitforplayer)
#ifdef DEDICATED
	sv_localclient = Cvar_Get( "sv_localclient", "1", CVAR_TEMP );
#else
	sv_localclient = Cvar_Get( "sv_localclient", "0", CVAR_TEMP );
#endif
	sv_manualframes = Cvar_Get( "sv_manualframes", "0", CVAR_TEMP );

	Cmd_AddCommand( "map", SV_Map_f );
	Cmd_AddCommand( "devmap", SV_Map_f );
	Cmd_AddCommand( "gamemap", SV_GameMap_f );
	Cmd_AddCommand( "restart", SV_Restart_f );
	Cmd_AddCommand( "savegame", SV_Savegame_f );
	// retail's auto-save: a plain savegame, a new <map><4 digits> slot
	// (level scripts in add-on paks stuffcmd it too)
	Cmd_AddCommand( "autosavegame", SV_Autosavegame_f );
	Cmd_AddCommand( "loadgame", SV_Loadgame_f );
	Cmd_AddCommand( "replay_record", SV_ReplayRecord_f );
	Cmd_AddCommand( "replay_stop", SV_ReplayStop_f );
	Cmd_AddCommand( "replay_play", SV_ReplayPlay_f );
	Cmd_AddCommand( "runframes", SV_RunFrames_f );
	Cmd_AddCommand( "statehash", SV_StateHash_f );
	Cmd_AddCommand( "reseed", SV_Reseed_f );
	FC_AddCommands();
}

/*
==================
SV_CheckSaveGame

The engine calls this after each command buffer run; FAKK2 saves happen when
the savegame command runs, so there is nothing pending.
==================
*/
void SV_CheckSaveGame( void ) {
}


/*
================
SV_ServerLoaded

openmohaa's interface calls this once its loading screen is done, to start
the level's clock. Here SV_SpawnLevel has already put the server in
SS_GAME (FAKK2 loads a level in one go), so there is nothing left to do.
================
*/
void SV_ServerLoaded( void ) {
}
