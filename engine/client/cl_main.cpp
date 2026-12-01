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
// cl_main.c  -- client main loop
//
// Open-F.A.K.K.2 (chunk 6.1): openmohaa's client main loop for one player on
// a local server. Kept: the connection handshake (getchallenge, connect,
// connectResponse), reliable commands, packet dispatch, timeouts, the frame
// and the hunk users. Removed: demos, downloads, the MOTD and authorize
// servers, the server browser and pings, rcon, the CD key, AVI capture,
// the update checker and the MOHAA multiplayer userinfo. The renderer is
// started through cl_renderer.c; the interface (uilib) is behind cl_ui.h.

#include "client.h"
#include "cl_uiapi.h"

// the interface's event system (engine/corepp/listener.h, which is donor
// C++ this file's warnings would trip on)
bool L_EventSystemStarted( void );
void L_InitEvents( void );
void L_ProcessPendingEvents();
#include "../server/server.h"
#include "../sys/sys_local.h"
#include "../fakkcompat/fakkcompat.h"
extern "C" {
#include "../sdl/sdl_window.h"
}

cvar_t	*cl_nodelta;
cvar_t	*cl_debugMove;

cvar_t	*cl_noprint;

cvar_t	*cl_timeout;
cvar_t	*cl_connect_timeout;
cvar_t	*cl_maxpackets;
cvar_t	*cl_packetdup;
cvar_t	*cl_timeNudge;
cvar_t	*cl_showTimeDelta;

cvar_t	*cl_shownet;
cvar_t	*cl_netprofile;
cvar_t	*cl_showSend;
cvar_t	*cl_timegraph;

cvar_t	*cl_freelook;
cvar_t	*cl_sensitivity;

cvar_t	*cl_mouseAccel;
cvar_t	*cl_mouseAccelOffset;
cvar_t	*cl_mouseAccelStyle;
cvar_t	*cl_showMouseRate;

cvar_t	*m_pitch;
cvar_t	*m_yaw;
cvar_t	*m_forward;
cvar_t	*m_side;
cvar_t	*m_filter;

cvar_t	*j_pitch;
cvar_t	*j_yaw;
cvar_t	*j_forward;
cvar_t	*j_side;
cvar_t	*j_up;
cvar_t	*j_pitch_axis;
cvar_t	*j_yaw_axis;
cvar_t	*j_forward_axis;
cvar_t	*j_side_axis;
cvar_t	*j_up_axis;

cvar_t	*cl_activeAction;
cvar_t	*cl_r_fullscreen;
cvar_t	*cl_consoleKeys;
cvar_t	*cl_renderer;

clientActive_t		cl;
clientConnection_t	clc;
clientStatic_t		cls;
clientGameExport_t	*cge;

static char cl_reconnectArgs[MAX_OSPATH];

// the camera offset cgame reads (get_camera_offset); CL_CameraLook
// (cl_input.cpp) sets it
qboolean camera_reset;
qboolean camera_active;
vec3_t camera_offset;

static qboolean cl_bCLSystemStarted = qfalse;

/*
===============
CL_UseLargeLightmap

FAKK2 maps have one lightmap size.
===============
*/
qboolean CL_UseLargeLightmap( const char *mapName ) {
	(void)mapName;
	return qtrue;
}

/*
===============
CL_CDDialog

Called by Com_Error when a cd is needed: never, for FAKK2.
===============
*/
void CL_CDDialog( void ) {
}

/*
======================
get_camera_offset
======================
*/
float *get_camera_offset( qboolean *lookactive, qboolean *resetview )
{
	*resetview = camera_reset;
	*lookactive = camera_active;
	return camera_offset;
}


/*
=======================================================================

CLIENT RELIABLE COMMAND COMMUNICATION

=======================================================================
*/

/*
======================
CL_AddReliableCommand

The given command will be transmitted to the server, and is gauranteed to
not have future usercmd_t executed before it is executed
======================
*/
void CL_AddReliableCommand( const char *cmd, qboolean isDisconnectCmd ) {
	int		index;

	(void)isDisconnectCmd;

	// if we would be losing an old command that hasn't been acknowledged,
	// we must drop the connection
	if ( clc.reliableSequence - clc.reliableAcknowledge > MAX_RELIABLE_COMMANDS ) {
		Com_Error( ERR_DROP, "Client command overflow" );
	}
	clc.reliableSequence++;
	index = clc.reliableSequence & ( MAX_RELIABLE_COMMANDS - 1 );
	Q_strncpyz( clc.reliableCommands[ index ], cmd, sizeof( clc.reliableCommands[ index ] ) );
}

//======================================================================

/*
=====================
CL_ShutdownAll
=====================
*/
/*
=================
CL_DestroyWindow

Closes the renderer and its window, and the input that reads that window
(sdl_input.c, started in CL_InitRef).
=================
*/
static void CL_DestroyWindow( void ) {
	IN_Shutdown();
	CLR_Shutdown( REF_DESTROY_WINDOW );
}

void CL_ShutdownAll( qboolean shutdownRef ) {
	// shutdown CGame
	CL_ShutdownCGame();
	// shutdown UI
	CL_ShutdownUI();

	// shutdown the renderer
	// (a renderer CL_FlushMemory already shut down, keeping the window, must
	// not be shut down twice)
	if ( shutdownRef ) {
		CL_DestroyWindow();
	} else if ( re && cls.rendererRegistered ) {
		CLR_Shutdown( REF_KEEP_WINDOW );		// don't destroy window or context
	}

	cls.uiStarted = qfalse;
	cls.cgameStarted = qfalse;
	cls.rendererRegistered = qfalse;
}

/*
=================
CL_FlushMemory

Called by CL_MapLoading, CL_Connect_f, and CL_ParseGamestate the only
ways a client gets into a game
Also called by Com_Error
=================
*/
void CL_FlushMemory( void ) {
	// shutdown all the client stuff
	CL_ShutdownCGame();
	UI_ClearState();
	// This renderer's BeginRegistration is a full R_Init (ioquake3's way, not
	// openmohaa's), so registering again needs the shutdown CL_ShutdownAll
	// does on a map load; otherwise every image and descriptor leaks.
	if ( re && cls.rendererRegistered ) {
		CLR_Shutdown( REF_KEEP_WINDOW );
	}
	cls.rendererRegistered = qfalse;
}

/*
=====================
CL_MapLoading

A local server is starting to load a map, so update the
screen to let the user know about it, then dump all client
memory on the hunk from cgame, ui, and renderer
=====================
*/
void CL_MapLoading( qboolean flush, const char *pszMapName ) {
	if ( !com_cl_running->integer ) {
		return;
	}

	UI_ClearState();
	UI_ForceMenuOff( qfalse );

	if ( !flush ) {
		// Don't do anything if it's not flushing
		return;
	}

	if ( pszMapName ) {
		// if we are already connected to the local host, stay connected
		if ( clc.state >= CA_CONNECTED && !Q_stricmp( clc.servername, "localhost" ) ) {
			clc.state = CA_CONNECTED;		// so the connect screen is drawn
			Com_Memset( clc.serverMessage, 0, sizeof( clc.serverMessage ) );
			Com_Memset( &cl.gameState, 0, sizeof( cl.gameState ) );
			clc.lastPacketSentTime = -9999;
		} else {
			// clear nextmap so the cinematic shutdown doesn't execute it
			Cvar_Set( "nextmap", "" );
			CL_Disconnect();
			Q_strncpyz( clc.servername, "localhost", sizeof( clc.servername ) );
			clc.state = CA_CHALLENGING;		// so the connect screen is drawn
			clc.connectStartTime = cls.realtime;
			clc.connectTime = -RETRANSMIT_TIMEOUT;
			NET_StringToAdr( clc.servername, &clc.serverAddress, NA_UNSPEC );
			// we don't need a challenge on the localhost

			CL_CheckForResend();
		}

		CL_FlushMemory();
		UI_BeginLoad( pszMapName );
	}
}

/*
=====================
CL_ClearState

Called before parsing a gamestate
=====================
*/
void CL_ClearState( void )
{
	CL_ShutdownCGame();

	UI_ClearState();

	Com_Memset( &cl, 0, sizeof( clientActive_t ) );
}

/*
=====================
CL_Disconnect

Called when a connection or cinematic is being terminated.
Goes from a connected state to either a menu state or a console state
Sends a disconnect message to the server
This is also called on Com_Error and Com_Quit, so it shouldn't cause any errors
=====================
*/
void CL_Disconnect( void ) {
	int mouseX, mouseY;

	if ( !com_cl_running || !com_cl_running->integer ) {
		return;
	}

	// shutting down the client so enter full screen ui mode
	Cvar_Set( "r_uiFullScreen", "1" );

	// a picture owed to a save belongs to the game being left
	SCR_CancelSaveShot();

	S_ClearSoundBuffer();

	// send a disconnect message to the server
	// send it a few times in case one is dropped
	if ( clc.state >= CA_CONNECTED ) {
		CL_AddReliableCommand( "disconnect", qtrue );
		CL_WritePacket();
		CL_WritePacket();
		CL_WritePacket();
	}

	// Don't reset the mouse every time the client disconnects (openmohaa)
	mouseX = cl.mousex;
	mouseY = cl.mousey;

	CL_ClearState();

	cl.mousex = mouseX;
	cl.mousey = mouseY;

	// wipe the client connection
	Com_Memset( &clc, 0, sizeof( clientConnection_t ) );

	clc.state = CA_DISCONNECTED;

	// allow cheats locally
	Cvar_Set( "sv_cheats", "1" );

	// not connected to a pure server anymore
	cl_connectedToPureServer = qfalse;
}

/*
===================
CL_AbnormalDisconnect
===================
*/
void CL_AbnormalDisconnect( void ) {
	CL_Disconnect();
	UI_ServerLoaded();

	if ( developer->integer ) {
		UI_OpenConsole();
	}
}

/*
===================
CL_ForwardCommandToServer

adds the current command line as a clientCommand
things like godmode, noclip, etc, are commands directed to the server,
so when they are typed in at the console, they will need to be forwarded.
===================
*/
void CL_ForwardCommandToServer( const char *string ) {
	char	*cmd;

	cmd = Cmd_Argv( 0 );

	// ignore key up commands
	if ( cmd[0] == '-' ) {
		return;
	}

	if ( clc.state < CA_CONNECTED || cmd[0] == '+' ) {
		Com_Printf( "Unknown command \"%s" S_COLOR_WHITE "\"\n", cmd );
		return;
	}

	if ( Cmd_Argc() > 1 ) {
		CL_AddReliableCommand( string, qfalse );
	} else {
		CL_AddReliableCommand( cmd, qfalse );
	}
}

/*
======================================================================

CONSOLE COMMANDS

======================================================================
*/

/*
==================
CL_ForwardToServer_f
==================
*/
static void CL_ForwardToServer_f( void ) {
	if ( clc.state != CA_ACTIVE ) {
		Com_Printf( "Not connected to a server.\n" );
		return;
	}

	// don't forward the first argument
	if ( Cmd_Argc() > 1 ) {
		CL_AddReliableCommand( Cmd_Args(), qfalse );
	}
}

/*
==================
CL_Disconnect_f
==================
*/
void CL_Disconnect_f( void ) {
	qboolean bConsoleState;

	if ( clc.state == CA_DISCONNECTED ) {
		return;
	}

	bConsoleState = UI_ConsoleIsOpen();

	Com_Printf( "\nDisconnected from server\n" );
	SV_Shutdown( "Disconnected from server\n" );

	if ( com_cl_running && com_cl_running->integer ) {
		CL_AbnormalDisconnect();
		CL_FlushMemory();
		CL_StartHunkUsers( qfalse );
	}

	UI_FocusMenuIfExists();

	if ( bConsoleState ) {
		UI_OpenConsole();
	} else {
		UI_CloseConsole();
	}
}

/*
================
CL_Reconnect_f
================
*/
static void CL_Reconnect_f( void ) {
	if ( !strlen( cl_reconnectArgs ) ) {
		return;
	}
	Cbuf_AddText( va( "connect %s\n", cl_reconnectArgs ) );
}

/*
================
CL_Connect
================
*/
void CL_Connect( const char *server, netadrtype_t family ) {
	const char *serverString;

	// save arguments for reconnect
	switch ( family ) {
	case NA_IP:
		Q_strncpyz( cl_reconnectArgs, "-4 ", sizeof( cl_reconnectArgs ) );
		break;
	case NA_IP6:
		Q_strncpyz( cl_reconnectArgs, "-6 ", sizeof( cl_reconnectArgs ) );
		break;
	default:
		cl_reconnectArgs[0] = 0;
		break;
	}

	Q_strcat( cl_reconnectArgs, sizeof( cl_reconnectArgs ), server );

	// clear any previous "server full" type messages
	clc.serverMessage[0] = 0;

	if ( com_sv_running->integer && !strcmp( server, "localhost" ) ) {
		// if running a local server, kill it
		SV_Shutdown( "Server quit" );
	}

	// make sure a local server is killed
	Cvar_Set( "sv_killserver", "1" );
	SV_Frame( 0 );

	CL_Disconnect();
	UI_CloseConsole();

	Q_strncpyz( clc.servername, server, sizeof( clc.servername ) );

	if ( !NET_StringToAdr( clc.servername, &clc.serverAddress, family ) ) {
		Com_Printf( "Bad server address\n" );
		clc.state = CA_DISCONNECTED;
		return;
	}
	if ( clc.serverAddress.port == 0 ) {
		clc.serverAddress.port = BigShort( PORT_SERVER );
	}
	serverString = NET_AdrToStringwPort( clc.serverAddress );

	Com_Printf( "%s resolved to %s\n", clc.servername, serverString );

	// no authorization; the server needs the challenge
	if ( NET_IsLocalAddress( clc.serverAddress ) ) {
		clc.state = CA_CHALLENGING;
	} else {
		clc.state = CA_CONNECTING;

		// Set a client challenge number that ideally is mirrored back by the server.
		clc.challenge = (int)( ( ( (unsigned int)rand() << 16 ) ^ (unsigned int)rand() ) ^ (unsigned int)Com_Milliseconds() );
	}

	clc.connectTime = -99999;	// CL_CheckForResend() will fire immediately
	clc.connectPacketCount = 0;
	clc.connectStartTime = cls.realtime;

	// server connection string
	Cvar_Set( "cl_currentServerAddress", server );
}

/*
================
CL_Connect_f
================
*/
static void CL_Connect_f( void ) {
	const char	*server;
	int			argc = Cmd_Argc();
	netadrtype_t family = NA_UNSPEC;

	if ( argc != 2 && argc != 3 ) {
		Com_Printf( "usage: connect [-4|-6] server\n" );
		return;
	}

	if ( argc == 2 ) {
		server = Cmd_Argv( 1 );
	} else {
		if ( !strcmp( Cmd_Argv( 1 ), "-4" ) ) {
			family = NA_IP;
		} else if ( !strcmp( Cmd_Argv( 1 ), "-6" ) ) {
			family = NA_IP6;
		} else {
			Com_Printf( "warning: only -4 or -6 as address type understood.\n" );
		}

		server = Cmd_Argv( 2 );
	}

	CL_Connect( server, family );
}

/*
=================
CL_Vid_Restart_f

Restart the video subsystem
=================
*/
void CL_Vid_Restart_f( void ) {
	// Open-F.A.K.K.2: the menus that are up come back afterwards, and the
	// pause a full-screen menu holds is let go: the cgame starts again and
	// waits for a snapshot, which a paused server never sends (a video
	// setting's Apply in the game left the screen black)
	UI_SaveMenusForRestart();
	Com_FakeUnpause();

	// shutdown the UI
	CL_ShutdownUI();
	// shutdown the CGame
	CL_ShutdownCGame();
	// shutdown the renderer and clear the renderer interface
	CL_DestroyWindow();

	cls.rendererRegistered = qfalse;
	cls.uiStarted = qfalse;

	// initialize the renderer interface
	CL_InitRef();

	// startup all the client stuff; this starts the cgame again when
	// connected (Open-F.A.K.K.2, chunk 6.6: openmohaa then started it a
	// second time, which loaded the world twice and dropped the level)
	CL_StartHunkUsers( qfalse );

	UI_RestoreMenusAfterRestart();
}

/*
==================
CL_ConfigString
==================
*/
const char *CL_ConfigString( int index ) {
	if ( index < 0 || index >= MAX_CONFIGSTRINGS ) {
		Com_Error( ERR_DROP, "CL_ConfigString: bad index: %i", index );
	}

	return &cl.gameState.stringData[ cl.gameState.stringOffsets[ index ] ];
}

/*
==================
CL_Configstrings_f
==================
*/
static void CL_Configstrings_f( void ) {
	int		i;
	int		ofs;

	if ( clc.state != CA_ACTIVE ) {
		Com_Printf( "Not connected to a server.\n" );
		return;
	}

	for ( i = 0 ; i < MAX_CONFIGSTRINGS ; i++ ) {
		ofs = cl.gameState.stringOffsets[ i ];
		if ( !ofs ) {
			continue;
		}
		Com_Printf( "%4i: %s\n", i, cl.gameState.stringData + ofs );
	}
}

/*
==============
CL_Clientinfo_f
==============
*/
static void CL_Clientinfo_f( void ) {
	Com_Printf( "--------- Client Information ---------\n" );
	Com_Printf( "state: %i\n", clc.state );
	Com_Printf( "Server: %s\n", clc.servername );
	Com_Printf( "User info settings:\n" );
	Info_Print( Cvar_InfoString( CVAR_USERINFO ) );
	Com_Printf( "--------------------------------------\n" );
}

/*
==============
CL_ClientState_f

Open-F.A.K.K.2: prints the connection state as a number and a name, and the
client's time, for test scripts (suite T6).
==============
*/
static void CL_ClientState_f( void ) {
	static const char *const names[] = {
		"uninitialized", "disconnected", "authorizing", "connecting", "challenging",
		"connected", "loading", "primed", "active", "cinematic"
	};
	const int state = (int)clc.state;

	Com_Printf( "clientstate %d %s %d\n", state,
		state >= 0 && state < (int)ARRAY_LEN( names ) ? names[ state ] : "?", cls.realtime );
}

//====================================================================

/*
=================
CL_CheckForResend

Resend a connect message if the last one has timed out
=================
*/
void CL_CheckForResend( void ) {
	int		port;
	size_t	i;
	char	info[MAX_INFO_STRING];
	char	data[MAX_INFO_STRING + 10];

	// resend if we haven't gotten a reply yet
	if ( clc.state != CA_CONNECTING && clc.state != CA_CHALLENGING ) {
		return;
	}

	if ( cls.realtime - clc.connectTime < RETRANSMIT_TIMEOUT ) {
		return;
	}

	clc.connectTime = cls.realtime;	// for retransmit requests
	clc.connectPacketCount++;

	switch ( clc.state ) {
	case CA_CONNECTING:
		CL_NET_OutOfBandPrint( clc.serverAddress, "getchallenge" );
		break;

	case CA_CHALLENGING:
		// sending back the challenge
		port = Cvar_VariableIntegerValue( "net_qport" );

		Q_strncpyz( info, Cvar_InfoString( CVAR_USERINFO ), sizeof( info ) );
		Info_SetValueForKey( info, "protocol", va( "%i", com_protocol->integer ) );
		Info_SetValueForKey( info, "qport", va( "%i", port ) );
		Info_SetValueForKey( info, "challenge", va( "%i", clc.challenge ) );
		Info_SetValueForKey( info, "version", com_shortversion->string );

		Q_strncpyz( data, "connect ", sizeof( data ) );
		// TTimo adding " " around the userinfo string to avoid truncated userinfo on the server
		//   (Com_TokenizeString tokenizes around spaces)
		data[8] = '"';

		for ( i = 0; i < strlen( info ); i++ ) {
			data[9 + i] = info[i];
		}
		data[9 + i] = '"';
		data[10 + i] = 0;

		// NOTE TTimo don't forget to set the right data length!
		NET_OutOfBandData( NS_CLIENT, clc.serverAddress, (byte *)&data[0], (int)( i + 10 ) );
		// the most current userinfo has been sent, so watch for any
		// newer changes to userinfo variables
		cvar_modifiedFlags &= ~CVAR_USERINFO;
		break;

	default:
		Com_Error( ERR_FATAL, "CL_CheckForResend: bad clc.state" );
	}
}

/*
===================
CL_DisconnectPacket

Sometimes the server can drop the client and the netchan based
disconnect can be lost.  If the client continues to send packets
to the server, the server will send out of band disconnect packets
to the client so it doesn't have to wait for the full timeout period.
===================
*/
static void CL_DisconnectPacket( netadr_t from ) {
	if ( clc.state < CA_AUTHORIZING ) {
		return;
	}

	// if not from our server, ignore it
	if ( !NET_CompareAdr( from, clc.netchan.remoteAddress ) ) {
		return;
	}

	// if we have received packets within three seconds, ignore it
	// (it might be a malicious spoof)
	if ( cls.realtime - clc.lastPacketTime < 3000 ) {
		return;
	}

	// drop the connection
	Com_Printf( "Server disconnected for unknown reason\n" );
	Cvar_Set( "com_errorMessage", "Server disconnected for unknown reason\n" );
	CL_Disconnect();
}

/*
=================
CL_ConnectionlessPacket

Responses to broadcasts, etc
=================
*/
static void CL_ConnectionlessPacket( netadr_t from, msg_t *msg ) {
	char	*s;
	char	*c;
	const char *reason;

	if ( cl_netprofile->integer ) {
		NetProfileAddPacket( &cls.netprofile.downstream, msg->cursize, NETPROF_PACKET_MESSAGE );
	}

	MSG_BeginReadingOOB( msg );
	MSG_ReadLong( msg );	// skip the -1

	MSG_ReadByte( msg ); // skip the direction byte

	s = MSG_ReadStringLine( msg );

	Cmd_TokenizeString( s );

	c = Cmd_Argv( 0 );

	Com_DPrintf( "CL packet %s: %s\n", NET_AdrToString( from ), c );

	// challenge from the server we are connecting to
	if ( !Q_stricmp( c, "challengeResponse" ) ) {
		if ( clc.state != CA_CONNECTING && clc.state != CA_AUTHORIZING ) {
			Com_Printf( "Unwanted challenge response received.  Ignored.\n" );
		} else {
			// start sending challenge repsonse instead of challenge request packets
			clc.challenge = atoi( Cmd_Argv( 1 ) );
			clc.state = CA_CHALLENGING;
			clc.connectPacketCount = 0;
			clc.connectTime = -99999;

			// take this address as the new server address.  This allows
			// a server proxy to hand off connections to multiple servers
			clc.serverAddress = from;
			Com_DPrintf( "challengeResponse: %d\n", clc.challenge );
		}
		return;
	}

	// server connection
	if ( !Q_stricmp( c, "connectResponse" ) ) {
		if ( clc.state >= CA_CONNECTED ) {
			Com_Printf( "Dup connect received.  Ignored.\n" );
			return;
		}
		if ( clc.state != CA_CHALLENGING ) {
			Com_Printf( "connectResponse packet while not connecting.  Ignored.\n" );
			return;
		}
		if ( !NET_CompareBaseAdr( from, clc.serverAddress ) ) {
			Com_Printf( "connectResponse from a different address.  Ignored.\n" );
			Com_Printf( "%s should have been %s\n", NET_AdrToString( from ),
				NET_AdrToString( clc.serverAddress ) );
			return;
		}

		Netchan_Setup( NS_CLIENT, &clc.netchan, from, Cvar_VariableIntegerValue( "net_qport" ),
			clc.challenge, qfalse );

		clc.state = CA_CONNECTED;
		clc.lastPacketSentTime = -9999;		// send first packet immediately
		return;
	}

	// a disconnect message from the server, which will happen if the server
	// dropped the connection but it is still getting packets from us
	if ( !Q_stricmp( c, "disconnect" ) ) {
		CL_DisconnectPacket( from );
		return;
	}

	// echo request from server
	if ( !Q_stricmp( c, "echo" ) ) {
		CL_NET_OutOfBandPrint( from, "%s", Cmd_Argv( 1 ) );
		return;
	}

	// print request from server
	if ( !Q_stricmp( c, "print" ) ) {
		s = MSG_ReadString( msg );
		Q_strncpyz( clc.serverMessage, s, sizeof( clc.serverMessage ) );
		Com_Printf( "%s", s );
		return;
	}

	// the server refused the client
	if ( !Q_stricmp( c, "droperror" ) ) {
		reason = MSG_ReadString( msg );
		Com_Printf( "Server dropped connection. Reason: %s", reason );
		Cvar_Set( "com_errorMessage", reason );
		CL_Disconnect_f();
		UI_ForceMenuOff( qtrue );
		UI_PushMenu( "errormessage" );
		return;
	}

	if ( !Q_stricmp( c, "wrongver" ) ) {
		reason = MSG_ReadString( msg );
		Cvar_Set( "com_errorMessage", va( "Server is version %s, you are using %s", reason,
			com_shortversion->string ) );
		CL_Disconnect_f();
		UI_ForceMenuOff( qtrue );
		UI_PushMenu( "errormessage" );
		return;
	}

	Com_DPrintf( "Unknown connectionless packet command: \"%s\".\n", c );
}


/*
=================
CL_PacketEvent

A packet has arrived from the main event loop
=================
*/
void CL_PacketEvent( netadr_t from, msg_t *msg ) {
	clc.lastPacketTime = cls.realtime;

	if ( msg->cursize >= 4 && *(int *)msg->data == -1 ) {
		CL_ConnectionlessPacket( from, msg );
		return;
	}

	if ( clc.state < CA_CONNECTED ) {
		return;		// can't be a valid sequenced packet
	}

	if ( msg->cursize < 4 ) {
		Com_Printf( "%s: Runt packet\n", NET_AdrToString( from ) );
		return;
	}

	//
	// packet from server
	//
	if ( !NET_CompareAdr( from, clc.netchan.remoteAddress ) ) {
		Com_DPrintf( "%s:sequenced packet without connection\n", NET_AdrToString( from ) );
		// FIXME: send a client disconnect?
		return;
	}

	if ( !CL_Netchan_Process( &clc.netchan, msg ) ) {
		return;		// out of order, duplicated, etc
	}

	// track the last message received so it can be returned in
	// client messages, allowing the server to detect a dropped
	// gamestate
	clc.serverMessageSequence = LittleLong( *(int *)msg->data );

	clc.lastPacketTime = cls.realtime;
	CL_ParseServerMessage( msg );
}

/*
==================
CL_CheckTimeout
==================
*/
static void CL_CheckTimeout( void ) {
	if ( com_sv_running->integer ) {
		// openmohaa: a client hosting the game (single player) cannot time out
		return;
	}

	//
	// check timeout
	//
	if ( ( !CL_CheckPaused() || !paused->integer )
		&& clc.state >= CA_CONNECTED && clc.state != CA_CINEMATIC
		&& cls.realtime - clc.lastPacketTime > cl_timeout->value * 1000 ) {
		if ( ++cl.timeoutcount > 5 ) {	// timeoutcount saves debugger
			Com_Printf( "\nServer connection timed out.\n" );
			SV_Shutdown( "\nServer connection timed out\n" );

			if ( com_cl_running && com_cl_running->integer ) {
				CL_AbnormalDisconnect();
				CL_FlushMemory();
				CL_StartHunkUsers( qfalse );
			}

			UI_ForceMenuOff( qtrue );
			UI_PushMenu( "servertimeout" );
		}
	} else {
		cl.timeoutcount = 0;
	}
}

/*
==================
CL_CheckPaused
Check whether client has been paused.
==================
*/
qboolean CL_CheckPaused( void )
{
	// if paused->modified is set, the cvar has only been changed in
	// this frame. Keep paused in this frame to ensure the server doesn't
	// lag behind.
	if ( paused->integer ) {
		return qtrue;
	}

	return qfalse;
}

//============================================================================

/*
==================
CL_CheckUserinfo
==================
*/
static void CL_CheckUserinfo( void ) {
	// don't add reliable commands when not yet connected
	if ( clc.state < CA_CHALLENGING ) {
		return;
	}

	// don't overflow the reliable command buffer when paused
	if ( CL_CheckPaused() ) {
		return;
	}

	// send a reliable userinfo update if needed
	if ( cvar_modifiedFlags & CVAR_USERINFO ) {
		cvar_modifiedFlags &= ~CVAR_USERINFO;
		CL_AddReliableCommand( va( "userinfo \"%s\"", Cvar_InfoString( CVAR_USERINFO ) ), qfalse );
	}
}

/*
==================
CL_SetFrameNumber

FAKK2's renderer keeps no per-frame TIKI cache, so there is nothing to tell it.
==================
*/
void CL_SetFrameNumber( int frameNumber ) {
	(void)frameNumber;
}

/*
==================
CL_FinishedIntro

Open-F.A.K.K.2 (chunk 6.5): false while FAKK2's start-up logos play
(cl_ui.cpp UI_StartIntro_f, the retail "dointro" command); the main menu
comes up when they end.
==================
*/
qboolean CL_FinishedIntro( void ) {
	return cls.startStage == 0 ? qtrue : qfalse;
}

void CL_FinishedStartStage( void ) {
	UI_NextIntroStage();
}

/*
==================
CL_Frame
==================
*/
/*
==================
after / afterframes

Open-F.A.K.K.2 (suites T6, chunk 6.7): "after <ms> <command>" and
"afterframes <frames> <command>" run one command later without holding up
the command buffer the way wait does, so what a key or controller button
binds runs at once, as in play, while a test script waits for its next step.
Times count from when the command runs; frames are client frames.
==================
*/
struct afterCommand_t {
	int			time;		// cls.realtime, or cls.framecount for frames
	qboolean	frames;
	char		text[ MAX_STRING_CHARS ];
};
static afterCommand_t	cl_after[ 512 ];
static int				cl_numAfter;

static void CL_After( qboolean frames ) {
	afterCommand_t *a;

	if ( Cmd_Argc() < 3 ) {
		Com_Printf( "usage: %s <%s> <command>\n", Cmd_Argv( 0 ), frames ? "frames" : "ms" );
		return;
	}
	if ( cl_numAfter == ARRAY_LEN( cl_after ) ) {
		Com_Printf( "%s: too many waiting\n", Cmd_Argv( 0 ) );
		return;
	}
	a = &cl_after[ cl_numAfter++ ];
	a->frames = frames;
	a->time = atoi( Cmd_Argv( 1 ) ) + ( frames ? cls.framecount : cls.realtime );
	Q_strncpyz( a->text, Cmd_ArgsFrom( 2 ), sizeof( a->text ) );
}

static void CL_After_f( void ) {
	CL_After( qfalse );
}

static void CL_AfterFrames_f( void ) {
	CL_After( qtrue );
}

static void CL_RunAfterCommands( void ) {
	int i = 0;

	while ( i < cl_numAfter ) {
		afterCommand_t *a = &cl_after[ i ];
		if ( ( a->frames ? cls.framecount : cls.realtime ) >= a->time ) {
			Cbuf_AddText( va( "%s\n", a->text ) );
			// keep the rest in order: commands due in the same frame run
			// in the order they were queued
			memmove( &cl_after[ i ], &cl_after[ i + 1 ], ( cl_numAfter - i - 1 ) * sizeof( cl_after[ 0 ] ) );
			cl_numAfter--;
		} else {
			i++;
		}
	}
}

void CL_Frame( int msec ) {
	if ( !com_cl_running->integer ) {
		return;
	}

	// Open-F.A.K.K.2: the start-up logos and the main menu play the retail
	// "dointro" music (music/intro.mus); a level's cgame sets its own
	// soundtrack, and it comes back when the client is disconnected again
	{
		static qboolean menuMusic;

		if ( clc.state == CA_DISCONNECTED && !com_sv_running->integer ) {
			if ( !menuMusic ) {
				// the level may have left the mood and volume elsewhere
				menuMusic = qtrue;
				MUSIC_NewSoundtrack( "music/intro" );
				MUSIC_UpdateMood( mood_normal, mood_normal );
				MUSIC_UpdateVolume( 1.0f, 0.0f );
			}
		} else {
			menuMusic = qfalse;
		}
	}

	if ( CL_FinishedIntro() ) {
		if ( clc.state == CA_DISCONNECTED ) {
			if ( !UI_MenuActive() && !com_sv_running->integer ) {
				// if disconnected, bring up the menu
				UI_MenuEscape( "main" );
			}
		} else if ( clc.state == CA_CINEMATIC ) {
			UI_ForceMenuOff( qtrue );
		}
	}

	// save the msec before checking pause
	cls.realFrametime = msec;

	// decide the simulation time
	cls.frametime = msec;

	cls.realtime += cls.frametime;

	CL_RunAfterCommands();

	// Open-F.A.K.K.2 (chunk 6.6): Alt+Enter and the video menu change
	// r_fullscreen; the window takes it when made again (SDL 3's full screen
	// is the desktop's, borderless)
	if ( cl_r_fullscreen->modified ) {
		cl_r_fullscreen->modified = qfalse;
		if ( cls.rendererRegistered ) {
			Cbuf_AddText( "vid_restart\n" );
		}
	}

	// what the interface posted for later (fades, menu moves)
	L_ProcessPendingEvents();

	if ( cl_timegraph->integer ) {
		SCR_DebugGraph( cls.realFrametime * 0.25f );
	}

	cls.timeScaled = com_timescale->integer != 1;

	// network profiling (openmohaa 2.0)
	if ( cl_netprofile->integer ) {
		if ( !cls.netprofile.initialized ) {
			memset( &cls.netprofile, 0, sizeof( cls.netprofile ) );
			cls.netprofile.initialized = qtrue;
		}

		cls.netprofile.downstream.updateTime = Com_Milliseconds();
		cls.netprofile.upstream.updateTime = cls.netprofile.downstream.updateTime;
	} else {
		cls.netprofile.initialized = qfalse;
	}

	// see if we need to update any userinfo
	CL_CheckUserinfo();

	// if we haven't gotten a packet in a long time,
	// drop the connection
	CL_CheckTimeout();

	// send intentions now
	CL_SendCmd();

	// resend a connection request if necessary
	CL_CheckForResend();

	// decide on the serverTime to render
	CL_SetCGameTime();

	CL_UpdateMouse();

	// update the screen
	SCR_UpdateScreen();

	// sound, after the client game has placed the listener and the loops
	// for this frame; the game's pause holds the world's sounds
	CL_SoundSubmodels();
	S_Update( msec, paused && paused->integer ? qtrue : qfalse );
	CL_SoundTrace();

	cls.framecount++;
}


//============================================================================

/*
============
CL_ShutdownRef
============
*/
void CL_ShutdownRef( void ) {
	CL_DestroyWindow();
}

/*
============================
CL_StartHunkUsers

After the server has cleared the hunk, these will need to be restarted
This is the only place that any of these functions are called from
============================
*/
void CL_StartHunkUsers( qboolean rendererOnly ) {
	(void)rendererOnly;

	if ( !com_cl_running ) {
		return;
	}

	if ( !com_cl_running->integer ) {
		return;
	}

	if ( !re ) {
		return;
	}

	if ( !cls.rendererRegistered ) {
		// after a shutdown that kept the window (CL_ShutdownAll on a map load);
		// marked loaded only once it has started, as the interface asks the
		// renderer for fonts when the start-up prints reach the console
		re->BeginRegistration( &cls.glconfig );
		cls.rendererRegistered = qtrue;
		cls.refSequence++;
		// the window size is known once the back end is up again
		cls.glconfig = *re->GetConfig();

		cls.whiteShader = re->RegisterShader( "*white" );
		UI_ResolutionChange();
	}

	if ( !cls.cgameStarted ) {
		if ( clc.state >= CA_LOADING && clc.state != CA_CINEMATIC ) {
			CL_InitCGame();
		}
	}

	if ( !cls.uiStarted ) {
		cls.uiStarted = qtrue;
		CL_InitializeUI();
	}
}

/*
============
CL_InitRef

Starts the renderer on the back end r_renderer names ("vulkan", or "metal"
on macOS), opening the window.
============
*/
/*
============
CL_RegisterRendererCvar

r_renderer, registered again at each renderer start so a back end picked in
the menus (latched) takes effect at vid_restart. Metal is the macOS default
(Vulkan runs there through MoltenVK); elsewhere Vulkan is the only back end.
============
*/
static void CL_RegisterRendererCvar( void ) {
	cl_renderer = Cvar_Get( "r_renderer", PLATFORM_DEFAULT_RENDERER, CVAR_ARCHIVE | CVAR_LATCH );
}

void CL_InitRef( void ) {
	rbKind_t kind;

	CL_RegisterRendererCvar();
	kind = CLR_KindForName( cl_renderer->string );

	Com_Printf( "----- Initializing Renderer ----\n" );

	if ( !CLR_Start( kind ) ) {
		Com_Error( ERR_FATAL, "Couldn't initialize the %s renderer", cl_renderer->string );
	}

	// keyboard, mouse and game controllers read the window CLR_Start opened
	IN_Init( SDLW_Window() );

	// CLR_Start begins the renderer's registration
	cl_r_fullscreen->modified = qfalse; // the window was made with it
	cls.rendererRegistered = qtrue;
	cls.refSequence++;
	cls.glconfig = *re->GetConfig();
	cls.whiteShader = re->RegisterShader( "*white" );

	Com_Printf( "-------------------------------\n" );

	// unpause so the cgame definately gets a snapshot and renders a frame
	Cvar_Set( "cl_paused", "0" );
}

//===========================================================================================

/*
====================
CL_Init
====================
*/
void CL_Init( void ) {
	int start, end;

	if ( cl_bCLSystemStarted ) {
		return;
	}

	cl_bCLSystemStarted = qtrue;

	Com_Printf( "----- Client Initialization -----\n" );

	start = Sys_Milliseconds();

	CL_ClearState();

	clc.state = CA_DISCONNECTED;	// no longer CA_UNINITIALIZED

	cls.realtime = 0;
	Key_SetCatcher( KEYCATCH_UI );

	CL_InitInput();

	// the interface's event system (engine/corepp listener.cpp)
	if ( !L_EventSystemStarted() ) {
		L_InitEvents();
	}

	//
	// register our variables
	//
	cl_noprint = Cvar_Get( "cl_noprint", "0", 0 );

	cl_timeout = Cvar_Get( "cl_timeout", "200", 0 );
	cl_connect_timeout = Cvar_Get( "cl_connect_timeout", "15", 0 );

	cl_timeNudge = Cvar_Get( "cl_timeNudge", "0", CVAR_TEMP );
	cl_shownet = Cvar_Get( "cl_shownet", "0", CVAR_TEMP );
	cl_netprofile = Cvar_Get( "cl_netprofile", "0", CVAR_TEMP );
	cl_showSend = Cvar_Get( "cl_showSend", "0", CVAR_TEMP );
	cl_showTimeDelta = Cvar_Get( "cl_showTimeDelta", "0", CVAR_TEMP );
	cl_timegraph = Cvar_Get( "timegraph", "0", CVAR_CHEAT );
	cl_activeAction = Cvar_Get( "activeAction", "", CVAR_TEMP );

	cl_yawspeed = Cvar_Get( "cl_yawspeed", "140", CVAR_ARCHIVE );
	cl_pitchspeed = Cvar_Get( "cl_pitchspeed", "140", CVAR_ARCHIVE );
	cl_anglespeedkey = Cvar_Get( "cl_anglespeedkey", "1.5", 0 );

	cl_maxpackets = Cvar_Get( "cl_maxpackets", "30", CVAR_ARCHIVE );
	cl_packetdup = Cvar_Get( "cl_packetdup", "1", CVAR_ARCHIVE );

	cl_run = Cvar_Get( "cl_run", "1", CVAR_ARCHIVE );
	cl_sensitivity = Cvar_Get( "sensitivity", "5", CVAR_ARCHIVE );
	cl_mouseAccel = Cvar_Get( "cl_mouseAccel", "0", CVAR_ARCHIVE );
	cl_freelook = Cvar_Get( "cl_freelook", "1", CVAR_ARCHIVE );

	// 0: legacy mouse acceleration
	// 1: new implementation
	cl_mouseAccelStyle = Cvar_Get( "cl_mouseAccelStyle", "0", CVAR_ARCHIVE );
	// offset for the power function (for style 1, ignored otherwise)
	// this should be set to the max rate value
	cl_mouseAccelOffset = Cvar_Get( "cl_mouseAccelOffset", "5", CVAR_ARCHIVE );
	Cvar_CheckRange( cl_mouseAccelOffset, 0.001f, 50000.0f, qfalse );

	cl_showMouseRate = Cvar_Get( "cl_showmouserate", "0", 0 );

	cl_r_fullscreen = Cvar_Get( "r_fullscreen", "0", CVAR_ARCHIVE );
	CL_RegisterRendererCvar();

	m_pitch = Cvar_Get( "m_pitch", "0.022", CVAR_ARCHIVE );
	m_yaw = Cvar_Get( "m_yaw", "0.022", CVAR_ARCHIVE );
	m_forward = Cvar_Get( "m_forward", "0.25", CVAR_ARCHIVE );
	m_side = Cvar_Get( "m_side", "0.25", CVAR_ARCHIVE );
	m_filter = Cvar_Get( "m_filter", "0", CVAR_ARCHIVE );

	j_pitch =        Cvar_Get( "j_pitch",        "0.022", CVAR_ARCHIVE );
	j_yaw =          Cvar_Get( "j_yaw",          "-0.022", CVAR_ARCHIVE );
	j_forward =      Cvar_Get( "j_forward",      "-0.25", CVAR_ARCHIVE );
	j_side =         Cvar_Get( "j_side",         "0.25", CVAR_ARCHIVE );
	j_up =           Cvar_Get( "j_up",           "0", CVAR_ARCHIVE );

	j_pitch_axis =   Cvar_Get( "j_pitch_axis",   "3", CVAR_ARCHIVE );
	j_yaw_axis =     Cvar_Get( "j_yaw_axis",     "2", CVAR_ARCHIVE );
	j_forward_axis = Cvar_Get( "j_forward_axis", "1", CVAR_ARCHIVE );
	j_side_axis =    Cvar_Get( "j_side_axis",    "0", CVAR_ARCHIVE );
	j_up_axis =      Cvar_Get( "j_up_axis",      "4", CVAR_ARCHIVE );

	Cvar_CheckRange( j_pitch_axis, 0, MAX_JOYSTICK_AXIS - 1, qtrue );
	Cvar_CheckRange( j_yaw_axis, 0, MAX_JOYSTICK_AXIS - 1, qtrue );
	Cvar_CheckRange( j_forward_axis, 0, MAX_JOYSTICK_AXIS - 1, qtrue );
	Cvar_CheckRange( j_side_axis, 0, MAX_JOYSTICK_AXIS - 1, qtrue );
	Cvar_CheckRange( j_up_axis, 0, MAX_JOYSTICK_AXIS - 1, qtrue );

	if ( m_pitch->value >= 0.0f ) {
		Cvar_Set( "m_invert_pitch", "0" );
	} else {
		Cvar_Set( "m_invert_pitch", "1" );
	}

	// ~ and `, as keys and characters
	cl_consoleKeys = Cvar_Get( "cl_consoleKeys", "~ ` 0x7e 0x60", CVAR_ARCHIVE );

	// userinfo
	Cvar_Get( "name", "Julie", CVAR_USERINFO | CVAR_ARCHIVE );
	Cvar_Get( "rate", "25000", CVAR_USERINFO | CVAR_ARCHIVE );
	Cvar_Get( "snaps", "20", CVAR_USERINFO | CVAR_ARCHIVE );
	Cvar_Get( "password", "", CVAR_USERINFO );

	//
	// register our commands
	//
	Cmd_AddCommand( "cmd", CL_ForwardToServer_f );
	Cmd_AddCommand( "configstrings", CL_Configstrings_f );
	Cmd_AddCommand( "clientinfo", CL_Clientinfo_f );
	Cmd_AddCommand( "clientstate", CL_ClientState_f );
	Cmd_AddCommand( "vid_restart", CL_Vid_Restart_f );
	Cmd_AddCommand( "disconnect", CL_Disconnect_f );
	Cmd_AddCommand( "saveshot", SCR_SaveShot_f );
	Cmd_AddCommand( "connect", CL_Connect_f );
	Cmd_AddCommand( "reconnect", CL_Reconnect_f );
	Cmd_AddCommand( "cgimportcalls", FC_PrintCGameImportCalls );
	Cmd_AddCommand( "cgimportexercise", FC_CGameExerciseCommand );
	Cmd_AddCommand( "after", CL_After_f );
	Cmd_AddCommand( "afterframes", CL_AfterFrames_f );

	CL_InitRef();

	S_Init();

	// after the configs: controller binds where none are set
	Key_SetDefaultPadBinds();

	SCR_Init();

	Cbuf_Execute( 0 );

	Cvar_Set( "cl_running", "1" );

	CL_StartHunkUsers( qfalse );

	end = Sys_Milliseconds();

	Com_Printf( "----- Client Initialization Complete ----- %i ms\n", end - start );
}


/*
===============
CL_Shutdown
===============
*/
void CL_Shutdown( const char *finalmsg, qboolean disconnect, qboolean quit ) {
	static qboolean recursive = qfalse;

	(void)quit;

	// check whether the client is running at all.
	if ( !( com_cl_running && com_cl_running->integer ) ) {
		return;
	}

	Com_Printf( "----- Client Shutdown (%s) -----\n", finalmsg );

	if ( recursive ) {
		printf( "recursive shutdown\n" );
		return;
	}
	recursive = qtrue;

	if ( disconnect ) {
		CL_Disconnect();
	}

	CL_ShutdownCGame();
	CL_ShutdownUI();
	S_Shutdown();
	CL_ShutdownRef();

	Cmd_RemoveCommand( "cmd" );
	Cmd_RemoveCommand( "configstrings" );
	Cmd_RemoveCommand( "clientinfo" );
	Cmd_RemoveCommand( "clientstate" );
	Cmd_RemoveCommand( "vid_restart" );
	Cmd_RemoveCommand( "disconnect" );
	Cmd_RemoveCommand( "saveshot" );
	Cmd_RemoveCommand( "connect" );
	Cmd_RemoveCommand( "reconnect" );
	Cmd_RemoveCommand( "cgimportcalls" );
	Cmd_RemoveCommand( "cgimportexercise" );
	Cmd_RemoveCommand( "after" );
	Cmd_RemoveCommand( "afterframes" );

	CL_ShutdownInput();

	Cvar_Set( "cl_running", "0" );

	recursive = qfalse;

	Com_Printf( "-----------------------\n" );

	Z_FreeTags( TAG_CLIENT );
	cl_bCLSystemStarted = qfalse;
}

/*
==============================================================================

What the SDL 3 platform layer reads from the client (engine/sdl/sdl_client.h)

==============================================================================
*/

extern "C" {

int CL_KeyCatchers( void ) {
	return cls.keyCatchers;
}

qboolean CL_IsLoading( void ) {
	return clc.state > CA_DISCONNECTED && clc.state < CA_ACTIVE ? qtrue : qfalse;
}

qboolean CL_IsFullscreen( void ) {
	return cls.glconfig.isFullscreen;
}

} // extern "C"
