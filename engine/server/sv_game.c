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
// sv_game.c -- interface to the game dll

#include "server.h"
#include "../fakkcompat/fakkcompat.h"



debugline_t *DebugLines;
int numDebugLines;
debugstring_t *DebugStrings;
int numDebugStrings;



void SV_GameError( const char *string ) {
	Com_Error( ERR_DROP, "%s", string );
}

void SV_GamePrint( const char *string ) {
	Com_Printf( "%s", string );
}

// these functions must be used instead of pointer arithmetic, because
// the game allocates gentities with private information after the server shared part
int	SV_NumForGentity( gentity_t *ent ) {
	int		num;

	num = (int)(( (byte *)ent - (byte *)sv.gentities ) / sv.gentitySize);

	return num;
}

gentity_t *SV_GentityNum( int num ) {
	gentity_t *ent;

	ent = (gentity_t *)((byte *)sv.gentities + sv.gentitySize*(num));

	return ent;
}

playerState_t *SV_GameClientNum( int num ) {
	playerState_t	*ps;

	ps = (playerState_t *)((byte *)sv.gameClients + sv.gameClientSize*(num));

	return ps;
}

svEntity_t	*SV_SvEntityForGentity( gentity_t *gEnt ) {
	if ( !gEnt || gEnt->s.number < 0 || gEnt->s.number >= MAX_GENTITIES ) {
		Com_Error( ERR_DROP, "SV_SvEntityForGentity: bad gEnt" );
	}
	return &sv.svEntities[ gEnt->s.number ];
}

gentity_t *SV_GEntityForSvEntity( svEntity_t *svEnt ) {
	int		num;

	num = (int)(svEnt - sv.svEntities);
	return SV_GentityNum( num );
}

// su44: MoHAA cg messages sending
typedef struct {
	byte *data;
	int cursize;
	byte *datatypes;
	int dtindex;
} cgm_t;

cgm_t g_CGMessages[MAX_CLIENTS];
qboolean g_CGMRecieve[MAX_CLIENTS] = { qfalse };
int nextTime[MAX_CLIENTS] = { 0 };

void SV_ClearCGMessage (int iClient)
{
	g_CGMessages[iClient].cursize = 0;
	g_CGMessages[iClient].dtindex = 0;
	if(g_CGMessages[iClient].data) {
		Z_Free(g_CGMessages[iClient].data);
		g_CGMessages[iClient].data = 0;
	}
	if(g_CGMessages[iClient].datatypes) {
		Z_Free(g_CGMessages[iClient].datatypes);
		g_CGMessages[iClient].datatypes = 0;
	}
	g_CGMRecieve[iClient] = 0;
}

void SV_ClearAllCGMessages (void)
{
	cgm_t *pCGM;
	int i;
	pCGM = g_CGMessages;
	for(i = 0; i < MAX_CLIENTS; i++,pCGM++) {
		pCGM->cursize = 0;
		pCGM->dtindex = 0;
		if(pCGM->data) {
			Z_Free(pCGM->data);
			pCGM->data = 0;
		}
		if(pCGM->datatypes) {
			Z_Free(pCGM->datatypes);
			pCGM->datatypes = 0;
		}
		g_CGMRecieve[i] = 0;
	}
}

#define CGM_DATA_SIZE 4096
#define CGM_DATATYPES_SIZE 8192

void SV_InitCGMessage (int iClient)
{
	cgm_t *pCGM;

	pCGM = &g_CGMessages[iClient];

	if ( pCGM->data == 0 )
		pCGM->data = Z_Malloc(CGM_DATA_SIZE);

	if ( pCGM->datatypes == 0 )
		pCGM->datatypes = Z_Malloc(CGM_DATA_SIZE);

	pCGM->cursize = 0;
	pCGM->dtindex = 0;

	g_CGMRecieve[iClient] = 0;
}

void SV_InitAllCGMessages (void)
{
	int i;

	SV_ClearAllCGMessages();
	for ( i = 0; i < svs.iNumClients; ++i )
		SV_InitCGMessage(i);
}

static void MSG_HandleCGMBufferOverflow(cgm_t* pCGM, qboolean isDatum) {
	int index;

	index = (int)(pCGM - g_CGMessages);
	if (!nextTime[index] || nextTime[index] < svs.time)
	{
		if (isDatum) {
			Com_DPrintf("CGM buffer for client %i overflowed number of datum\n", index);
		} else {
			Com_DPrintf("CGM buffer for client %i overflowed size of data\n", index);
		}
		nextTime[index] = svs.time + 5000;
	}
}

static void MSG_WriteCGMBits (cgm_t *pCGM, int value, int bits)
{
	if (CGM_DATA_SIZE - pCGM->cursize < 4) {
		MSG_HandleCGMBufferOverflow(pCGM, qfalse);
		return;
	}
	if(CGM_DATATYPES_SIZE - pCGM->dtindex < 1) {
		MSG_HandleCGMBufferOverflow(pCGM, qtrue);
		return;
	}

	if (bits > 32)
		Com_Error(ERR_DROP, "PF_MSG_WriteBits: bad bits %i", bits);

	if(bits < 0)
		bits = -bits;

	if(bits <= 8) {
		// append single byte
		pCGM->data[pCGM->cursize] = value;
		pCGM->cursize++;
	} else if(bits <= 16) {
		// append short (two bytes)
		*((short*)(&pCGM->data[pCGM->cursize])) = value;
		pCGM->cursize+=2;
	} else if(bits <= 32) {
		// append integer (4 bytes)
		*((int*)(&pCGM->data[pCGM->cursize])) = value;	
		pCGM->cursize+=4;
	}
	// save datatype
	pCGM->datatypes[pCGM->dtindex] = bits;
	pCGM->dtindex++;
}

void PF_MSG_WriteBits (int value, int bits)
{
	cgm_t *pCGM;
	int i;
	pCGM = g_CGMessages;
	for( i = 0; i < svs.iNumClients; i++, pCGM++ ) {
		if(g_CGMRecieve[i] == 0) 
			continue;
		MSG_WriteCGMBits(pCGM,value,bits);
	}
}

void PF_MSG_WriteChar (int c)
{
	cgm_t *pCGM;
	int i;
	pCGM = g_CGMessages;
	for(i = 0; i < svs.iNumClients; i++,pCGM++) {
		if(g_CGMRecieve[i] == 0) 
			continue;
		// write 8 bit character
		MSG_WriteCGMBits(pCGM,c,8);
	}
}

void PF_MSG_WriteByte (int c)
{
	cgm_t *pCGM;
	int i;
	pCGM = g_CGMessages;
	for(i = 0; i < svs.iNumClients; i++,pCGM++) {
		if(g_CGMRecieve[i] == 0) 
			continue;
		// write 8 bit unsigned byte
		MSG_WriteCGMBits(pCGM,c,8);
	}
}

void PF_MSG_WriteSVC (int c)
{
	cgm_t *pCGM;
	int i;
	pCGM = g_CGMessages;
	for(i = 0; i < svs.iNumClients; i++,pCGM++) {
		if(g_CGMRecieve[i] == 0) 
			continue;
		MSG_WriteCGMBits(pCGM,c,8);
	}
}

void PF_MSG_WriteShort (int c)
{
	cgm_t *pCGM;
	int i;
	pCGM = g_CGMessages;
	for(i = 0; i < svs.iNumClients; i++,pCGM++) {
		if(g_CGMRecieve[i] == 0) 
			continue;
		MSG_WriteCGMBits(pCGM,c,16);
	}
}

void PF_MSG_WriteLong (int c)
{
 	cgm_t *pCGM;
	int i;
	pCGM = g_CGMessages;
	for(i = 0; i < svs.iNumClients; i++,pCGM++) {
		if(g_CGMRecieve[i] == 0) 
			continue;
		MSG_WriteCGMBits(pCGM,c,32);
	}
}

void PF_MSG_WriteFloat (float f)
{
	union {
		float fl;
		int l;
	} dat;
 	cgm_t *pCGM;
	int i;
	dat.fl = f;
	pCGM = g_CGMessages;
	for(i = 0; i < svs.iNumClients; i++,pCGM++) {
		if(g_CGMRecieve[i] == 0) 
			continue;
		MSG_WriteCGMBits(pCGM,dat.l,32);
	}
}

void PF_MSG_WriteString (const char *s)
{
 	cgm_t *pCGM;
	int i;
	size_t j, l;
	l = strlen(s);
	l+=1; // include trailing zero
	pCGM = g_CGMessages;
	for(i = 0; i < svs.iNumClients; i++,pCGM++) {
		if(g_CGMRecieve[i] == 0) 
			continue;
		for(j = 0; j < l; j++) {
			MSG_WriteCGMBits(pCGM,s[j],8);
		}
	}
}

void PF_MSG_WriteAngle8 (float f)
{
 	cgm_t *pCGM;
	int i;
	pCGM = g_CGMessages;
	for(i = 0; i < svs.iNumClients; i++,pCGM++) {
		if(g_CGMRecieve[i] == 0) 
			continue;
		MSG_WriteCGMBits(pCGM,f * 256.0 / 360.0,8);
	}
}

void PF_MSG_WriteAngle16 (float f)
{
 	cgm_t *pCGM;
	int i;
	pCGM = g_CGMessages;
	for(i = 0; i < svs.iNumClients; i++,pCGM++) {
		if(g_CGMRecieve[i] == 0) 
			continue;
		MSG_WriteCGMBits(pCGM,ANGLE2SHORT(f),16);
	}
}

void PF_MSG_WriteCoord (float f)
{
 	cgm_t *pCGM;
	int i;

	// 19th bit is a sign
	int write = abs((int)(f * 16.f));
	if(f < 0) {
		write |= 262144;
	} else {
		write &= ~262144;
	}

	pCGM = g_CGMessages;
	for(i = 0; i < svs.iNumClients; i++,pCGM++) {
		if(g_CGMRecieve[i] == 0) 
			continue;
		MSG_WriteCGMBits(pCGM, write, 19);
	}
}

void PF_MSG_WriteDir (vec_t *dir)
{
 	cgm_t *pCGM;
	int i;
	byte b;
	b = DirToByte(dir);
	pCGM = g_CGMessages;
	for(i = 0; i < svs.iNumClients; i++,pCGM++) {
		if(g_CGMRecieve[i] == 0) 
			continue;
		MSG_WriteCGMBits(pCGM,b,8);
	}
}

void PF_MSG_StartCGM (int type)
{
    cgm_t *pCGM;
    int i;

	pCGM = g_CGMessages;
	for(i = 0; i < svs.iNumClients; i++,pCGM++) {
		if(g_CGMRecieve[i] == 0) 
			continue;
		if(pCGM->cursize <= 0) {
			// always put "svc_cgameMessage" byte at the beginning of CGM block
			MSG_WriteCGMBits(pCGM,svc_cgameMessage,8);
		} else {
			// single bit means that there is one more message in block
			MSG_WriteCGMBits(pCGM, 1, 1);
		}
		// write CG message type
		MSG_WriteCGMBits(pCGM, type, 6);
	}
}

void PF_MSG_EndCGM (void)
{
	memset(g_CGMRecieve,0,sizeof(g_CGMRecieve));
}

void PF_MSG_SetClient (int iClient)
{
	memset(g_CGMRecieve,0,sizeof(g_CGMRecieve));
	if(g_CGMessages[iClient].data && (g_CGMessages[iClient].cursize <= 3967))
	{
		g_CGMRecieve[iClient] = 1;
	}
}

void MSG_SetBroadcastAll(void)
{
	cgm_t *pCGM;
	client_t* client;
	int i;

	pCGM = g_CGMessages;
	for(i = 0; i < svs.iNumClients; i++,pCGM++) {
		client = &svs.clients[i];

		if (!client->gentity || !client->gentity->inuse) {
			continue;
		}

		if (client->state == CS_FREE) {
			continue;
		}

		if (!pCGM->data || pCGM->cursize >= 3968) {
			MSG_HandleCGMBufferOverflow(pCGM, qfalse);
			continue;
		}

		g_CGMRecieve[i] = qtrue;
	}
}

void MSG_SetBroadcastVisible(const vec_t* vPos, const vec_t* vPosB)
{
    byte *clientpvs;
    int posBcluster;
    int poscluster;
    int posBarea;
    int posarea;
    int posBleaf;
    int posleaf;
    int clientcluster;
    int clientarea;
    int leafnum;
    client_t *pClient;
    int i;
	cgm_t *pCGM;

	posleaf = CM_PointLeafnum(vPos);
	posarea = CM_LeafArea(posleaf);
	poscluster = CM_LeafCluster(posleaf);

	if (vPosB) {
		posBleaf = CM_PointLeafnum(vPosB);
		posBarea = CM_LeafArea(posBleaf);
		posBcluster = CM_LeafCluster(posBleaf);
	} else {
		posBarea = 0;
		posBcluster = 0;
	}

	pCGM = g_CGMessages;
	pClient = svs.clients;

	for(i = 0; i < svs.iNumClients; i++,pCGM++,pClient++) {
		if (!pClient->gentity || !pClient->gentity->inuse) {
			// The entity can be null on map load
			continue;
		}

		if(pClient->state == CS_FREE) {
			continue;
		}

		leafnum = CM_PointLeafnum(pClient->gentity->s.origin);
		clientarea = CM_LeafArea(leafnum);
		clientcluster = CM_LeafCluster(leafnum);
		clientpvs = CM_ClusterPVS(clientcluster);

		if (!CM_AreasConnected(clientarea, posarea) && (!vPosB || !CM_AreasConnected(clientarea, posBarea))) {
			continue;
		}

		if (!(clientpvs[poscluster >> 3] & (1 << (poscluster & 7))) && (!vPosB || !(clientpvs[posBcluster >> 3] & (1 << (posBcluster & 7))))) {
			continue;
		}

		if (!pCGM->data || pCGM->cursize >= 3968) {
			MSG_HandleCGMBufferOverflow(pCGM, qfalse);
			continue;
		}

		g_CGMRecieve[i] = qtrue;
	}
}
void MSG_SetBroadcastHearable ( const vec_t *vPos, const vec_t *vPosB)
{
	// su44: in MoHAA's, MSG_SetBroadcastAll is used here,
	// but I'd rather use MSG_SetBroadcastVisible with
	// PHS instead of PVS data
	MSG_SetBroadcastAll();
}
void SV_WriteCGMToClient (client_t *client, msg_t *msg)
{
//	byte *pBuffer;
	cgm_t *pCGMMsg;
//	int i;
	int clientNum;

	clientNum = (int)(client - svs.clients);;
	pCGMMsg = &g_CGMessages[clientNum];
	if ( pCGMMsg->data )
	{
		if ( pCGMMsg->cursize > 0 )
		{
			int curDTIndex;
			byte *data;
			// write end of message - single false bit
			MSG_WriteCGMBits(pCGMMsg, 0, 1);
			data = pCGMMsg->data;
			for(curDTIndex = 0; curDTIndex < pCGMMsg->dtindex; curDTIndex++) {
				int bits = pCGMMsg->datatypes[curDTIndex];
				if(bits <= 8) {
					MSG_WriteBits(msg, *data, bits);
					data++;
				} else if(bits <= 16) {
					MSG_WriteBits(msg, *(short*)data, bits);
					data+=2;
				} else if(bits <= 32) {
					MSG_WriteBits(msg, *(int*)data, bits);
					data+=4;
				}
			
			}
			pCGMMsg->cursize = 0;
			pCGMMsg->dtindex = 0;
		}
	}
}

/*
=================
SV_inPVS

Also checks portalareas so that doors block sight
=================
*/
qboolean SV_inPVS (const vec3_t p1, const vec3_t p2)
{
	int		leafnum;
	int		cluster;
	int		area1, area2;
	byte	*mask;

	leafnum = CM_PointLeafnum (p1);
	cluster = CM_LeafCluster (leafnum);
	area1 = CM_LeafArea (leafnum);
	mask = CM_ClusterPVS (cluster);

	leafnum = CM_PointLeafnum (p2);
	cluster = CM_LeafCluster (leafnum);
	area2 = CM_LeafArea (leafnum);
	if ( mask && (!(mask[cluster>>3] & (1<<(cluster&7)) ) ) )
		return qfalse;
	if (!CM_AreasConnected (area1, area2))
		return qfalse;		// a door blocks sight
	return qtrue;
}


/*
=================
SV_inPVSIgnorePortals

Does NOT check portalareas
=================
*/
qboolean SV_inPVSIgnorePortals( const vec3_t p1, const vec3_t p2)
{
	int		leafnum;
	int		cluster;
	byte	*mask;

	leafnum = CM_PointLeafnum (p1);
	cluster = CM_LeafCluster (leafnum);
	mask = CM_ClusterPVS (cluster);

	leafnum = CM_PointLeafnum (p2);
	cluster = CM_LeafCluster (leafnum);

	if ( mask && (!(mask[cluster>>3] & (1<<(cluster&7)) ) ) )
		return qfalse;

	return qtrue;
}



















































/*
===============
SV_GameSendServerCommand

Sends a command string to a client
===============
*/
void SV_GameSendServerCommand( int clientNum, const char *text, ... )
{
	char tmp[1] = { 0 };
	char* buffer;
    size_t length = 1;
    va_list va;

    va_start(va, text);
    length = vsnprintf(tmp, 0, text, va);
    va_end(va);

    if (!length || length == -1) {
        return;
    }

	//
	// allocate variadic arguments on stack
	//
	buffer = (char*)alloca(length + 1);

    va_start(va, text);
    vsnprintf(buffer, length + 1, text, va);
    va_end(va);

    if (clientNum == -1) {
        SV_SendServerCommand(NULL, "%s", buffer);
    } else {
        if (clientNum < 0 || clientNum >= sv_maxclients->integer) {
            return;
        }
        SV_SendServerCommand(svs.clients + clientNum, "%s", buffer);
    }
}

/*
===============
SV_GameDropClient

Disconnects the client with a message
===============
*/
void SV_GameDropClient( int clientNum, const char *reason ) {
	if ( clientNum < 0 || clientNum >= sv_maxclients->integer ) {
		return;
	}
	SV_DropClient( svs.clients + clientNum, reason );	
}

/*
=================
SV_SetBrushModel

sets mins and maxs for inline bmodels
=================
*/
void SV_SetBrushModel( gentity_t *ent, const char *name ) {
	clipHandle_t	h;
	vec3_t			mins, maxs;

	if( !name ) {
		Com_Error( ERR_DROP, "SV_SetBrushModel: NULL" );
	}

	if( name[ 0 ] != '*' ) {
		Com_Error( ERR_DROP, "SV_SetBrushModel: %s isn't a brush model", name );
	}

	ent->s.modelindex = atoi( name + 1 );
	h = CM_InlineModel( ent->s.modelindex );
	CM_ModelBounds( h, mins, maxs );
	// While a saved level is read, the archive has already restored the
	// entity's size, which the game may have changed after spawning (a
	// PushObject shrinks its box by a unit); the saved size stays.
	if( !sv.readingLevel || ( VectorCompare( ent->mins, vec3_origin ) && VectorCompare( ent->maxs, vec3_origin ) ) ) {
		VectorCopy( mins, ent->mins );
		VectorCopy( maxs, ent->maxs );
	}
	ent->bmodel = qtrue;

	// FAKK2's game sets a brush entity's contents itself (Entity::setSolidType)
	// and restores them from a save before setting the model again, so the
	// engine leaves them as they are

	SV_LinkEntity( ent );
}

/*
========================
SV_AdjustAreaPortalState
========================
*/
void SV_AdjustAreaPortalState( gentity_t *ent, qboolean open ) {
	svEntity_t	*svEnt;

	svEnt = SV_SvEntityForGentity( ent );
	if( svEnt->areanum2 == -1 ) {
		return;
	}
	CM_AdjustAreaPortalState( svEnt->areanum, svEnt->areanum2, open );
}

/*
========================
SV_EntityContact
========================
*/
qboolean SV_EntityContact( vec3_t mins, vec3_t maxs, gentity_t *gEnt )
{
	clipHandle_t ch;
	trace_t trace;

	ch = SV_ClipHandleForEntity( gEnt );
	CM_TransformedBoxTrace( &trace, vec3_origin, vec3_origin, mins, maxs, ch, -1, gEnt->s.origin, gEnt->currentAngles, qfalse );
	return trace.startsolid;
}


/*
===============
SV_GetServerinfo

===============
*/
void SV_GetServerinfo( char *buffer, int bufferSize ) {
	if( bufferSize < 1 ) {
		Com_Error( ERR_DROP, "SV_GetServerinfo: bufferSize == %i", bufferSize );
	}
	Q_strncpyz( buffer, Cvar_InfoString( CVAR_SERVERINFO ), bufferSize );
}

/*
===============
SV_LocateGameData

===============
*/
void SV_LocateGameData( gentity_t *gEnts, int numGEntities, int sizeofGEntity_t,
	playerState_t *clients, int sizeofGameClient ) {
	sv.gentities = ( gentity_t * )gEnts;
	sv.gentitySize = sizeofGEntity_t;
	sv.num_entities = numGEntities;

	sv.gameClients = clients;
	sv.gameClientSize = sizeofGameClient;
}

/*
===============
SV_SetFarPlane
===============
*/
void SV_SetFarPlane( int farplane )
{
	if( farplane )
	{
		sv.farplane = ( farplane + 32 ) * ( farplane + 32 );
	}
	else
	{
		sv.farplane = 0;
	}
}

/*
===============
SV_SetSkyPortal
===============
*/
void SV_SetSkyPortal( qboolean skyportal )
{
	sv.skyportal = skyportal;
}

/*
===============
SV_GetUsercmd
===============
*/
void SV_GetUsercmd( int clientNum, usercmd_t *cmd ) {
	if( clientNum < 0 || clientNum >= sv_maxclients->integer ) {
		Com_Error( ERR_DROP, "SV_GetUsercmd: bad clientNum:%i", clientNum );
	}
	*cmd = svs.clients[ clientNum ].lastUsercmd;
}

/*
===============
PF_centerprintf
===============
*/
void PF_centerprintf( gentity_t *ent, const char *fmt, ... )
{
	va_list va;
	char msg[ 2048 ];

	if( ent->s.number >= svs.iNumClients )
	{
		return;
	}

	va_start( va, fmt );
	Q_vsnprintf( msg, sizeof( msg ), fmt, va );
	va_end( va );

	if( strlen( msg ) > 256 ) {
		Com_DPrintf( "Centerprint text exceeds buffer size\n" );
	}

	strncpy( svs.clients[ ent->s.number ].stringToPrint, msg, sizeof(svs.clients[ent->s.number].stringToPrint));
}

/*
===============
PF_locationprintf
===============
*/
void PF_locationprintf( gentity_t *ent, int x, int y, const char *fmt, ... )
{
	va_list va;
	char msg[ 2048 ];

	if( ent->s.number >= svs.iNumClients )
	{
		return;
	}

	va_start( va, fmt );
	Q_vsnprintf( msg, sizeof( msg ), fmt, va );
	va_end( va );

	if( strlen( msg ) > 256 ) {
		Com_DPrintf( "Locationprint text exceeds buffer size\n" );
	}

	strncpy( svs.clients[ ent->s.number ].stringToPrint, msg, sizeof(svs.clients[ent->s.number].stringToPrint) );
	svs.clients[ ent->s.number ].XOffset = x;
	svs.clients[ ent->s.number ].YOffset = y;
	svs.clients[ ent->s.number ].locprint = qtrue;
}

/*
=====================
SV_AddGameCommand
=====================
*/
void SV_AddGameCommand( const char *cmdName, xcommand_t function ) {
	Cmd_AddCommand( cmdName, function );
}

/*
===============
SV_Malloc
===============
*/
void *SV_Malloc( size_t size )
{
	return Z_TagMalloc( (int)size, TAG_GAME );
}

void SV_Free( void* ptr )
{
	Z_Free( ptr );
}

/*
===============
SV_ShutdownGameProgs

Called every time a map changes
===============
*/
void SV_ShutdownGameProgs( void ) {
	if( !ge ) {
		return;
	}

	ge->Shutdown();
	if ( ge->error_message ) {
		Com_Printf( "Game Error during shutdown: %s\n", ge->error_message );
	}
	Sys_UnloadGame();

	// Free all memory allocated by the game module
	Z_FreeTags(TAG_GAME);

	ge = NULL;
}










/*
===============
SV_GameKickForReason

Kicks the client with a message and reason
===============
*/
void SV_GameKickClientForReason( int clientNum, const char *reason ) {
	if ( clientNum < 0 || clientNum >= sv_maxclients->integer ) {
		return;
	}
	SV_KickClientForReason( svs.clients + clientNum, reason );	
}

/*
===============
SV_InitGameProgs

Called on a normal map change, not on a map_restart
===============
*/
void SV_InitGameProgs( void ) {
	cvar_t	*seed;
	int		randomSeed;

	ge = (game_export_t *)Sys_GetGameAPI( FC_GameImports() );
	if ( !ge ) {
		Com_Error( ERR_DROP, "failed to load the game module" );
	}
	if ( ge->apiversion != GAME_API_VERSION ) {
		int version = ge->apiversion;

		Sys_UnloadGame();
		ge = NULL;
		Com_Error( ERR_DROP, "game module is version %d, expected %d", version, GAME_API_VERSION );
	}

	// sv_seed fixes the game's random seed (determinism tests, so only with
	// developer: audit A8.2); 0 uses the clock
	seed = Cvar_Get( "sv_seed", "0", CVAR_TEMP );
	randomSeed = seed->integer && developer->integer ? seed->integer : Com_Milliseconds();

	ge->Init( svs.time, randomSeed );
	SV_CheckGameError();
}


/*
====================
SV_GameCommand

See if the current console command is claimed by the game
====================
*/
qboolean SV_GameCommand( void ) {
	if ( sv.state != SS_GAME ) {
		return qfalse;
	}

	return ge->ConsoleCommand();
}

