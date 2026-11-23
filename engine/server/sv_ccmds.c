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

#include "server.h"

#ifndef DEDICATED
#    include "../client/client.h"
#    include "../client/snd_local.h"
#    include "../uilib/ui_public.h"
#endif



/*
===============================================================================

OPERATOR CONSOLE ONLY COMMANDS

These commands can only be entered from stdin or by a remote operator datagram
===============================================================================
*/


/*
==================
SV_GetPlayerByHandle

Returns the player with player id or name from Cmd_Argv(1)
==================
*/
static client_t *SV_GetPlayerByHandle( void ) {
	client_t	*cl;
	int			i;
	char		*s;
	char		cleanName[64];

	// make sure server is running
	if ( !com_sv_running->integer ) {
		return NULL;
	}

	if ( Cmd_Argc() < 2 ) {
		Com_Printf( "No player specified.\n" );
		return NULL;
	}

	s = Cmd_Argv(1);

	// Check whether this is a numeric player handle
	for(i = 0; s[i] >= '0' && s[i] <= '9'; i++);
	
	if(!s[i])
	{
		int plid = atoi(s);

		// Check for numeric playerid match
		if(plid >= 0 && plid < sv_maxclients->integer)
		{
			cl = &svs.clients[plid];
			
			if(cl->state)
				return cl;
		}
	}

	// check for a name match
	for ( i=0, cl=svs.clients ; i < sv_maxclients->integer ; i++,cl++ ) {
		if ( !cl->state ) {
			continue;
		}
		if ( !Q_stricmp( cl->name, s ) ) {
			return cl;
		}

		Q_strncpyz( cleanName, cl->name, sizeof(cleanName) );
		Q_CleanStr( cleanName );
		if ( !Q_stricmp( cleanName, s ) ) {
			return cl;
		}
	}

	Com_Printf( "Player %s is not on the server\n", s );

	return NULL;
}

/*
==================
SV_GetPlayerByNum

Returns the player with idnum from Cmd_Argv(1)
==================
*/
static client_t *SV_GetPlayerByNum( void ) {
	client_t	*cl;
	int			i;
	int			idnum;
	char		*s;

	// make sure server is running
	if ( !com_sv_running->integer ) {
		return NULL;
	}

	if ( Cmd_Argc() < 2 ) {
		Com_Printf( "No player specified.\n" );
		return NULL;
	}

	s = Cmd_Argv(1);

	for (i = 0; s[i]; i++) {
		if (s[i] < '0' || s[i] > '9') {
			Com_Printf( "Bad slot number: %s\n", s);
			return NULL;
		}
	}
	idnum = atoi( s );
	if ( idnum < 0 || idnum >= sv_maxclients->integer ) {
		Com_Printf( "Bad client slot: %i\n", idnum );
		return NULL;
	}

	cl = &svs.clients[idnum];
	if ( !cl->state ) {
		Com_Printf( "Client %i is not active\n", idnum );
		return NULL;
	}
	return cl;
}

//=========================================================


/*
==================
SV_Kick_f

Kick a user off of the server  FIXME: move to game
==================
*/
static void SV_Kick_f( void ) {
	client_t	*cl;
	int			i;
	char        *reason = NULL;

	// make sure server is running
	if ( !com_sv_running->integer ) {
		Com_Printf( "Server is not running.\n" );
		return;
	}

	if ( Cmd_Argc() < 2 ) {
		Com_Printf ("Usage: kick <player name> [reason]\nkick all = kick everyone\nkick allbots = kick all bots\n");
		return;
	}

	// Check if there's a reason provided
	if ( Cmd_Argc() >= 3 ) {
		reason = Cmd_ArgsFrom(2);
	}

	cl = SV_GetPlayerByHandle();
	if ( !cl ) {
		if ( !Q_stricmp(Cmd_Argv(1), "all") ) {
			for ( i=0, cl=svs.clients ; i < sv_maxclients->integer ; i++,cl++ ) {
				if ( !cl->state ) {
					continue;
				}
				if( cl->netchan.remoteAddress.type == NA_LOOPBACK ) {
					continue;
				}
				SV_DropClient( cl, "was kicked" );
				cl->lastPacketTime = svs.time;	// in case there is a funny zombie
			}
		}
		else if ( !Q_stricmp(Cmd_Argv(1), "allbots") ) {
			for ( i=0, cl=svs.clients ; i < sv_maxclients->integer ; i++,cl++ ) {
				if ( !cl->state ) {
					continue;
				}
				if( cl->netchan.remoteAddress.type != NA_BOT ) {
					continue;
				}
				SV_DropClient( cl, "was kicked" );
				cl->lastPacketTime = svs.time;	// in case there is a funny zombie
			}
		}
		return;
	}
	if( cl->netchan.remoteAddress.type == NA_LOOPBACK ) {
		SV_SendServerCommand(NULL, "print \"%s\"", "Cannot kick host player\n");
		return;
	}

    SV_KickClientForReason(cl, reason);
	
	cl->lastPacketTime = svs.time;	// in case there is a funny zombie
}
/*
==================
SV_KickAll_f

Kick all users off of the server
==================
*/
static void SV_KickAll_f( void ) {
	client_t *cl;
	int i;

	// make sure server is running
	if( !com_sv_running->integer ) {
		Com_Printf( "Server is not running.\n" );
		return;
	}

	for( i = 0, cl = svs.clients; i < sv_maxclients->integer; i++, cl++ ) {
		if( !cl->state ) {
			continue;
		}

		if( cl->netchan.remoteAddress.type == NA_LOOPBACK ) {
			continue;
		}

		SV_DropClient( cl, "was kicked" );
		cl->lastPacketTime = svs.time; // in case there is a funny zombie
	}
}

/*
==================
SV_KickNum_f

Kick a user off of the server, optionally with a reason
==================
*/
static void SV_KickNum_f( void ) {
	client_t	*cl;
	char        *reason = NULL;

	// make sure server is running
	if ( !com_sv_running->integer ) {
		Com_Printf( "Server is not running.\n" );
		return;
	}

	if ( Cmd_Argc() < 2 ) {
		Com_Printf ("Usage: %s <client number> [reason]\n", Cmd_Argv(0));
		return;
	}

	cl = SV_GetPlayerByNum();
	if ( !cl ) {
		return;
	}
	if( cl->netchan.remoteAddress.type == NA_LOOPBACK ) {
		Com_Printf("Cannot kick host player\n");
		return;
	}

	// Check if there's a reason provided
	if ( Cmd_Argc() >= 3 ) {
		reason = Cmd_ArgsFrom(2);
	}

    SV_KickClientForReason(cl, reason);
	
	cl->lastPacketTime = svs.time;	// in case there is a funny zombie
}


/*
==================
SV_RehashBans_f

Load saved bans from file.
==================
*/
static void SV_RehashBans_f(void)
{
	int index, filelen;
	fileHandle_t readfrom;
	char *textbuf, *curpos, *maskpos, *newlinepos, *endpos, *reasonpos;
	char filepath[MAX_QPATH];
	
	serverBansCount = 0;
	
	if(!sv_banFile->string || !*sv_banFile->string)
		return;

	Com_sprintf(filepath, sizeof(filepath), "%s/%s", FS_GetCurrentGameDir(), sv_banFile->string);

	if((filelen = (int)(FS_BaseDir_FOpenFileRead(filepath, &readfrom))) >= 0)
	{
		if(filelen < 2)
		{
			// Don't bother if file is too short.
			FS_FCloseFile(readfrom);
			return;
		}

		curpos = textbuf = Z_Malloc(filelen);
		
		filelen = (int)(FS_Read(textbuf, filelen, readfrom));
		FS_FCloseFile(readfrom);
		
		endpos = textbuf + filelen;
		
		for(index = 0; index < SERVER_MAXBANS && curpos + 2 < endpos; index++)
		{
			// find the end of the address string
			for(maskpos = curpos + 2; maskpos < endpos && *maskpos != ' '; maskpos++);
			
			if(maskpos + 1 >= endpos)
				break;

			*maskpos = '\0';
			maskpos++;
			
			// find the end of the subnet specifier
			for(newlinepos = maskpos; newlinepos < endpos && *newlinepos != '\n' && *newlinepos != ':'; newlinepos++);
			
			if(newlinepos >= endpos)
				break;
			
			if(*newlinepos == ':') {
				// We have a reason
				*newlinepos = '\0';
				reasonpos = newlinepos + 1;
				
				// Find the end of the reason string
				for(newlinepos = reasonpos; newlinepos < endpos && *newlinepos != '\n'; newlinepos++);
				
				if(newlinepos >= endpos)
					break;
				
				*newlinepos = '\0';
				Q_strncpyz(serverBans[index].reason, reasonpos, sizeof(serverBans[index].reason));
			} else {
				// No reason
				*newlinepos = '\0';
				serverBans[index].reason[0] = '\0';
			}
			
			if(NET_StringToAdr(curpos + 2, &serverBans[index].ip, NA_UNSPEC))
			{
				serverBans[index].isexception = (curpos[0] != '0');
				serverBans[index].subnet = atoi(maskpos);
				
				if(serverBans[index].ip.type == NA_IP &&
				   (serverBans[index].subnet < 1 || serverBans[index].subnet > 32))
				{
					serverBans[index].subnet = 32;
				}
				else if(serverBans[index].ip.type == NA_IP6 &&
					(serverBans[index].subnet < 1 || serverBans[index].subnet > 128))
				{
					serverBans[index].subnet = 128;
				}
			}
			
			curpos = newlinepos + 1;
		}
			
		serverBansCount = index;
		
		Z_Free(textbuf);
	}
}

/*
==================
SV_WriteBans

Save bans to file.
==================
*/
static void SV_WriteBans(void)
{
	int index;
	fileHandle_t writeto;
	char filepath[MAX_QPATH];
	
	if(!sv_banFile->string || !*sv_banFile->string)
		return;
	
	Com_sprintf(filepath, sizeof(filepath), "%s/%s", FS_GetCurrentGameDir(), sv_banFile->string);

	if((writeto = FS_BaseDir_FOpenFileWrite_HomeState(filepath)))
	{
		char writebuf[128 + MAX_REASON_LENGTH];
		serverBan_t *curban;
		
		for(index = 0; index < serverBansCount; index++)
		{
			curban = &serverBans[index];
			
			if(curban->reason[0]) {
				Com_sprintf(writebuf, sizeof(writebuf), "%d %s %d:%s\n",
						curban->isexception, NET_AdrToString(curban->ip), curban->subnet, curban->reason);
			} else {
				Com_sprintf(writebuf, sizeof(writebuf), "%d %s %d\n",
						curban->isexception, NET_AdrToString(curban->ip), curban->subnet);
			}
			
			FS_Write(writebuf, strlen(writebuf), writeto);
		}

		FS_FCloseFile(writeto);
	}
}

/*
==================
SV_DelBanEntryFromList

Remove a ban or an exception from the list.
==================
*/

static qboolean SV_DelBanEntryFromList(int index)
{
	if(index == serverBansCount - 1)
		serverBansCount--;
	else if(index < ARRAY_LEN(serverBans) - 1)
	{
		memmove(serverBans + index, serverBans + index + 1, (serverBansCount - index - 1) * sizeof(*serverBans));
		serverBansCount--;
	}
	else
		return qtrue;

	return qfalse;
}

/*
==================
SV_ParseCIDRNotation

Parse a CIDR notation type string and return a netadr_t and suffix by reference
==================
*/

static qboolean SV_ParseCIDRNotation(netadr_t *dest, int *mask, char *adrstr)
{
	char *suffix;
	
	suffix = strchr(adrstr, '/');
	if(suffix)
	{
		*suffix = '\0';
		suffix++;
	}

	if(!NET_StringToAdr(adrstr, dest, NA_UNSPEC))
		return qtrue;

	if(suffix)
	{
		*mask = atoi(suffix);
		
		if(dest->type == NA_IP)
		{
			if(*mask < 1 || *mask > 32)
				*mask = 32;
		}
		else
		{
			if(*mask < 1 || *mask > 128)
				*mask = 128;
		}
	}
	else if(dest->type == NA_IP)
		*mask = 32;
	else
		*mask = 128;
	
	return qfalse;
}

/*
==================
SV_AddBanToList

Ban a user from being able to play on this server based on his ip address.
==================
*/

static void SV_AddBanToList(qboolean isexception)
{
	char *banstring;
	char *reason = NULL;
	char addy2[NET_ADDRSTRMAXLEN];
	netadr_t ip;
	int index, argc, mask;
	serverBan_t *curban;
	client_t *cl = NULL;
	qboolean isdigit_only;
	
	// make sure server is running
	if ( !com_sv_running->integer ) {
		Com_Printf( "Server is not running.\n" );
		return;
	}

	argc = Cmd_Argc();
	
	if ( argc < 2 )
	{
		Com_Printf ("Usage: %s (ip[/subnet] | clientnum [subnet] [reason])\n", Cmd_Argv(0));
		return;
	}

	if(serverBansCount >= ARRAY_LEN(serverBans))
	{
		Com_Printf ("Error: Maximum number of bans/exceptions exceeded.\n");
		return;
	}

	banstring = Cmd_Argv(1);
	
	// Get optional reason - can be at arg 2 for IP bans or arg 3 for client num bans
	if(strchr(banstring, '.') || strchr(banstring, ':'))
	{
		// IP address ban 
		if(argc >= 3) {
			reason = Cmd_ArgsFrom(2);
		}

		if(SV_ParseCIDRNotation(&ip, &mask, banstring))
		{
			Com_Printf("Error: Invalid address %s\n", banstring);
			return;
		}
	}
	else
	{
		// client num ban
		cl = SV_GetPlayerByNum();

		if ( !cl )
		{
			Com_Printf("Error: Playernum %s does not exist.\n", Cmd_Argv(1));
			return;
		}
		
		ip = cl->netchan.remoteAddress;
		
		if(argc >= 3)
		{
			// Check if second argument is all digits (CIDR notation)
			isdigit_only = qtrue;
			for(index = 0; Cmd_Argv(2)[index]; index++) {
				if(Cmd_Argv(2)[index] < '0' || Cmd_Argv(2)[index] > '9') {
					isdigit_only = qfalse;
					break;
				}
			}
			
			if(isdigit_only) {
				// Second arg is CIDR mask
				mask = atoi(Cmd_Argv(2));
			
				if(ip.type == NA_IP)
				{
					if(mask < 1 || mask > 32)
						mask = 32;
				}
				else
				{
					if(mask < 1 || mask > 128)
						mask = 128;
				}

				// Get optional reason after subnet
				if(argc >= 4) {
					reason = Cmd_ArgsFrom(3);
				}
			} else {
				// Second arg is start of reason
				reason = Cmd_ArgsFrom(2);
				mask = (ip.type == NA_IP6) ? 128 : 32;
			}
		}
		else {
			mask = (ip.type == NA_IP6) ? 128 : 32;
		}
	}

	if(ip.type != NA_IP && ip.type != NA_IP6)
	{
		Com_Printf("Error: Can ban players connected via the internet only.\n");
		return;
	}

	// first check whether a conflicting ban exists that would supersede the new one.
	for(index = 0; index < serverBansCount; index++)
	{
		curban = &serverBans[index];
		
		if(curban->subnet <= mask)
		{
			if((curban->isexception || !isexception) && NET_CompareBaseAdrMask(curban->ip, ip, curban->subnet))
			{
				Q_strncpyz(addy2, NET_AdrToString(ip), sizeof(addy2));
				
				Com_Printf("Error: %s %s/%d supersedes %s %s/%d\n", curban->isexception ? "Exception" : "Ban",
					   NET_AdrToString(curban->ip), curban->subnet,
					   isexception ? "exception" : "ban", addy2, mask);
				return;
			}
		}
		if(curban->subnet >= mask)
		{
			if(!curban->isexception && isexception && NET_CompareBaseAdrMask(curban->ip, ip, mask))
			{
				Q_strncpyz(addy2, NET_AdrToString(curban->ip), sizeof(addy2));
			
				Com_Printf("Error: %s %s/%d supersedes already existing %s %s/%d\n", isexception ? "Exception" : "Ban",
					   NET_AdrToString(ip), mask,
					   curban->isexception ? "exception" : "ban", addy2, curban->subnet);
				return;
			}
		}
	}

	// now delete bans that are superseded by the new one
	index = 0;
	while(index < serverBansCount)
	{
		curban = &serverBans[index];
		
		if(curban->subnet > mask && (!curban->isexception || isexception) && NET_CompareBaseAdrMask(curban->ip, ip, mask))
			SV_DelBanEntryFromList(index);
		else
			index++;
	}

	serverBans[serverBansCount].ip = ip;
	serverBans[serverBansCount].subnet = mask;
	serverBans[serverBansCount].isexception = isexception;
	
	if(reason) {
		Q_strncpyz(serverBans[serverBansCount].reason, reason, sizeof(serverBans[serverBansCount].reason));
	} else {
		serverBans[serverBansCount].reason[0] = '\0';
	}
	
	serverBansCount++;
	
	SV_WriteBans();

	// Find and kick any connected clients matching the banned IP
	for(index = 0; index < sv_maxclients->integer; index++) {
		client_t *kickcl = &svs.clients[index];
		
		if(!kickcl->state)
			continue;

		if ( NET_CompareBaseAdrMask(kickcl->netchan.remoteAddress, ip, mask) ) {
			if ( reason ) {
				SV_NET_OutOfBandPrint(&svs.netprofile, kickcl->netchan.remoteAddress,
					"droperror\nYou have been banned from this server for:\n%s", reason);
				
				SV_SendServerCommand(NULL, "print \"" HUD_MESSAGE_WHITE "%s was banned for %s\n\"", kickcl->name, reason);
				
				SV_DropClient(kickcl, va("was banned for %s", reason));
			} else {
				SV_NET_OutOfBandPrint(&svs.netprofile, kickcl->netchan.remoteAddress,
					"droperror\nYou have been banned from this server");

				SV_SendServerCommand(NULL, "print \"" HUD_MESSAGE_WHITE "%s was banned\n\"", kickcl->name);
				
				SV_DropClient(kickcl, "was banned");
			}
			kickcl->lastPacketTime = svs.time;
		}
	}

	Com_Printf("Added %s: %s/%d%s%s\n", isexception ? "ban exception" : "ban",
			NET_AdrToString(ip), mask,
			reason ? " with reason: " : "",
			reason ? reason : "");
}

/*
==================
SV_DelBanFromList

Remove a ban or an exception from the list.
==================
*/

static void SV_DelBanFromList(qboolean isexception)
{
	int index, count = 0, todel, mask;
	netadr_t ip;
	char *banstring;
	
	// make sure server is running
	if ( !com_sv_running->integer ) {
		Com_Printf( "Server is not running.\n" );
		return;
	}
	
	if(Cmd_Argc() != 2)
	{
		Com_Printf ("Usage: %s (ip[/subnet] | num)\n", Cmd_Argv(0));
		return;
	}

	banstring = Cmd_Argv(1);
	
	if(strchr(banstring, '.') || strchr(banstring, ':'))
	{
		serverBan_t *curban;
		
		if(SV_ParseCIDRNotation(&ip, &mask, banstring))
		{
			Com_Printf("Error: Invalid address %s\n", banstring);
			return;
		}
		
		index = 0;
		
		while(index < serverBansCount)
		{
			curban = &serverBans[index];
			
			if(curban->isexception == isexception		&&
			   curban->subnet >= mask 			&&
			   NET_CompareBaseAdrMask(curban->ip, ip, mask))
			{
				Com_Printf("Deleting %s %s/%d\n",
					   isexception ? "exception" : "ban",
					   NET_AdrToString(curban->ip), curban->subnet);
					   
				SV_DelBanEntryFromList(index);
			}
			else
				index++;
		}
	}
	else
	{
		todel = atoi(Cmd_Argv(1));

		if(todel < 1 || todel > serverBansCount)
		{
			Com_Printf("Error: Invalid ban number given\n");
			return;
		}
	
		for(index = 0; index < serverBansCount; index++)
		{
			if(serverBans[index].isexception == isexception)
			{
				count++;
			
				if(count == todel)
				{
					Com_Printf("Deleting %s %s/%d\n",
					   isexception ? "exception" : "ban",
					   NET_AdrToString(serverBans[index].ip), serverBans[index].subnet);

					SV_DelBanEntryFromList(index);

					break;
				}
			}
		}
	}
	
	SV_WriteBans();
}


/*
==================
SV_ListBans_f

List all bans and exceptions on console
==================
*/

static void SV_ListBans_f(void)
{
	int index, count;
	serverBan_t *ban;

	// make sure server is running
	if ( !com_sv_running->integer ) {
		Com_Printf( "Server is not running.\n" );
		return;
	}
	
	// List all bans
	for(index = count = 0; index < serverBansCount; index++)
	{
		ban = &serverBans[index];
		if(!ban->isexception)
		{
			count++;

			Com_Printf("Ban #%d: %s/%d", count,
					NET_AdrToString(ban->ip), ban->subnet);
					
			if(ban->reason[0]) {
				Com_Printf(" - Reason: %s", ban->reason);
			}
			
			Com_Printf("\n");
		}
	}
	// List all exceptions
	for(index = count = 0; index < serverBansCount; index++)
	{
		ban = &serverBans[index];
		if(ban->isexception)
		{
			count++;

			Com_Printf("Except #%d: %s/%d", count,
					NET_AdrToString(ban->ip), ban->subnet);
					
			if(ban->reason[0]) {
				Com_Printf(" - Reason: %s", ban->reason);
			}
			
			Com_Printf("\n");
		}
	}
}

/*
==================
SV_FlushBans_f

Delete all bans and exceptions.
==================
*/

static void SV_FlushBans_f(void)
{
	// make sure server is running
	if ( !com_sv_running->integer ) {
		Com_Printf( "Server is not running.\n" );
		return;
	}

	serverBansCount = 0;
	
	// empty the ban file.
	SV_WriteBans();
	
	Com_Printf("All bans and exceptions have been deleted.\n");
}

static void SV_BanAddr_f(void)
{
	SV_AddBanToList(qfalse);
}

static void SV_ExceptAddr_f(void)
{
	SV_AddBanToList(qtrue);
}

static void SV_BanDel_f(void)
{
	SV_DelBanFromList(qfalse);
}

static void SV_ExceptDel_f(void)
{
	SV_DelBanFromList(qtrue);
}

/*
** SV_Strlen -- skips color escape codes
*/
static int SV_Strlen( const char *str ) {
	const char *s = str;
	int count = 0;

	while ( *s ) {
		//if ( Q_IsColorString( s ) ) {
		//	s += 2;
		//} else {
			count++;
			s++;
		//}
	}

	return count;
}

/*
================
SV_Status_f
================
*/
static void SV_Status_f(void) {
	int				i;
	size_t			j, l;
	client_t		*cl;
	playerState_t	*ps;
	const char*		s;
	const char		*colName[8];
	size_t			len;
	unsigned int	colSize[8];
	int				ping;
	char			padding[64];

	// make sure server is running
	if (!com_sv_running->integer) {
		Com_Printf("Server is not running.\n");
		return;
	}

	//
	// Added in OPM
	//  Dynamic column size.
	//
	//  Some programs use fixed-size columns
	//  and may not parse information correctly
	//

	colName[0] = "num";
	colSize[0] = (unsigned int)(strlen(colName[0]));
	colName[1] = "health";
	colSize[1] = (unsigned int)(strlen(colName[1]));
	colName[2] = "ping";
	colSize[2] = (unsigned int)(strlen(colName[2]));
	colName[3] = "name";
	colSize[3] = 15;
	colName[4] = "lastmsg";
	colSize[4] = 7;
	colName[5] = "address";
	colSize[5] = 21;
	colName[6] = "qport";
	colSize[6] = 5;
	colName[7] = "rate";
	colSize[7] = 5;

	//
	// Find IPv6 clients and adjust the IP address column size
	//

	for (i = 0, cl = svs.clients; i < svs.iNumClients; i++, cl++)
	{
		if (cl->state == CS_FREE) {
			continue;
		}

		if (cl->netchan.remoteAddress.type == NA_IP6) {
			colSize[5] = 38;
			break;
		}
	}

	Com_Printf("map: %s\n", sv_mapname->string);

	//
	// Print column header name
	//

	for (i = 0; i < 8; i++) {
		// Column name
		len = strlen(colName[i]);
		Com_Printf("%s", colName[i]);

		// Padding
		for (j = 0; j < (ARRAY_LEN(padding) - 1) && (colSize[i] - j >= len); j++) {
			padding[j] = ' ';
		}
		padding[j] = 0;

		if (j > 0) {
			Com_Printf("%s", padding);
		}
	}
	Com_Printf("\n");

	//
	// Print column header padding
	//

	for (i = 0; i < 8; i++) {
		for (j = 0; j < (ARRAY_LEN(padding) - 1) && (j < colSize[i]); j++) {
			padding[j] = '-';
		}
		padding[j] = 0;

		Com_Printf("%s ", padding);
	}
	Com_Printf("\n");

	//
	// Print values
	//

	for (i = 0, cl = svs.clients; i < svs.iNumClients; i++, cl++)
	{
		if (cl->state == CS_FREE) {
			continue;
		}

		Com_Printf("%*u ", colSize[0], i);
		ps = SV_GameClientNum(i);
		// FAKK2's playerState_t has no scores; show STAT_HEALTH (stats[0])
		Com_Printf("%*i ", colSize[1], ps->stats[0]);

		if (cl->state == CS_CONNECTED)
			Com_Printf("CNCT ");
		else if (cl->state == CS_ZOMBIE)
			Com_Printf("ZMBI ");
		else
		{
			ping = cl->ping < 9999 ? cl->ping : 9999;
			Com_Printf("%*u ", colSize[2], ping);
		}

		Com_Printf("%s ", cl->name);
		l = SV_Strlen(cl->name);
		if (l < colSize[3]) {
			l = colSize[3] - l;
			for (j = 0; j < l; j++) {
				Com_Printf(" ");
			}
		}

		Com_Printf("%*u ", colSize[4], svs.time - cl->lastPacketTime);

		s = NET_AdrToStringwPort(cl->netchan.remoteAddress);
		Com_Printf("%s ", s);

		len = strlen(s);
		if (len < colSize[5]) {
			l = colSize[5] - strlen(s);
			for (j = 0; j < l; j++) {
				Com_Printf(" ");
			}
		}

		Com_Printf( "%*u", colSize[6], cl->netchan.qport );

		Com_Printf(" %*u", colSize[7], cl->rate);

		Com_Printf("\n");
	}
	Com_Printf("\n");
}

/*
==================
SV_ConSay_f
==================
*/
static void SV_ConSay_f(void) {
	char	*p;
	char	text[1024];

	// make sure server is running
	if ( !com_sv_running->integer ) {
		Com_Printf( "Server is not running.\n" );
		return;
	}

	if ( Cmd_Argc () < 2 ) {
		return;
	}

	Q_strncpyz (text, "console: ", sizeof(text));
	p = Cmd_Args();

	if ( *p == '"' ) {
		p++;
		p[strlen(p)-1] = 0;
	}

	strcat(text, p);

	Com_Printf("%s\n", text);
	SV_SendServerCommand(NULL, "print \"" HUD_MESSAGE_CHAT_WHITE "%s\n\"", text);
}

/*
==================
SV_ConTell_f
==================
*/
static void SV_ConTell_f(void) {
	char	*p;
	char	text[1024];
	client_t	*cl;

	// make sure server is running
	if ( !com_sv_running->integer ) {
		Com_Printf( "Server is not running.\n" );
		return;
	}

	if ( Cmd_Argc() < 3 ) {
		Com_Printf ("Usage: tell <client number> <text>\n");
		return;
	}

	cl = SV_GetPlayerByNum();
	if ( !cl ) {
		return;
	}

	Q_strncpyz(text, "(private) console: ", sizeof(text));
	p = Cmd_ArgsFrom(2);

	if ( *p == '"' ) {
		p++;
		p[strlen(p)-1] = 0;
	}

	strcat(text, p);

	Com_Printf("%s\n", text);
	SV_SendServerCommand(cl, "print \"" HUD_MESSAGE_CHAT_WHITE "%s\n\"", text);
}


/*
==================
SV_ConSayto_f
==================
*/
static void SV_ConSayto_f(void) {
	char		*p;
	char		text[1024];
	client_t	*cl;
	char		*rawname;
	char		name[MAX_NAME_LENGTH];
	char		cleanName[MAX_NAME_LENGTH];
	client_t	*saytocl;
	int			i;

	// make sure server is running
	if ( !com_sv_running->integer ) {
		Com_Printf( "Server is not running.\n" );
		return;
	}

	if ( Cmd_Argc() < 3 ) {
		Com_Printf ("Usage: sayto <player name> <text>\n");
		return;
	}

	rawname = Cmd_Argv(1);
	
	//allowing special characters in the console 
	//with hex strings for player names
	Com_FieldStringToPlayerName( name, MAX_NAME_LENGTH, rawname );

	saytocl = NULL;
	for ( i=0, cl=svs.clients ; i < sv_maxclients->integer ; i++,cl++ ) {
		if ( !cl->state ) {
			continue;
		}
		Q_strncpyz( cleanName, cl->name, sizeof(cleanName) );
		Q_CleanStr( cleanName );

		if ( !Q_stricmp( cleanName, name ) ) {
			saytocl = cl;
			break;
		}
	}
	if( !saytocl )
	{
		Com_Printf ("No such player name: %s.\n", name);
		return;
	}

	Q_strncpyz(text, "(private) console: ", sizeof(text));
	p = Cmd_ArgsFrom(2);

	if ( *p == '"' ) {
		p++;
		p[strlen(p)-1] = 0;
	}

	strcat(text, p);

	Com_Printf("%s\n", text);
	SV_SendServerCommand(saytocl, "print \"" HUD_MESSAGE_CHAT_WHITE "%s\n\"", text);
}




/*
===========
SV_Serverinfo_f

Examine the serverinfo string
===========
*/
static void SV_Serverinfo_f( void ) {
	Com_Printf ("Server info settings:\n");
	Info_Print ( Cvar_InfoString( CVAR_SERVERINFO ) );
}


/*
===========
SV_Systeminfo_f

Examine or change the serverinfo string
===========
*/
static void SV_Systeminfo_f( void ) {
	Com_Printf ("System info settings:\n");
	Info_Print ( Cvar_InfoString( CVAR_SYSTEMINFO ) );
}


/*
===========
SV_DumpUser_f

Examine all a users info strings FIXME: move to game
===========
*/
static void SV_DumpUser_f( void ) {
	client_t	*cl;

	// make sure server is running
	if ( !com_sv_running->integer ) {
		Com_Printf( "Server is not running.\n" );
		return;
	}

	if ( Cmd_Argc() != 2 ) {
		Com_Printf ("Usage: info <userid>\n");
		return;
	}

	cl = SV_GetPlayerByHandle();
	if ( !cl ) {
		return;
	}

	Com_Printf( "userinfo\n" );
	Com_Printf( "--------\n" );
	Info_Print( cl->userinfo );
}

/*
=================
SV_KillServer
=================
*/
static void SV_KillServer_f( void ) {
	SV_Shutdown( "killserver" );
}



//===========================================================


/*
==================
SV_CompletePlayerName
==================
*/
static void SV_CompletePlayerName( char *args, int argNum ) {
	if( argNum == 2 ) {
		char		names[MAX_CLIENTS][MAX_NAME_LENGTH];
		const char	*namesPtr[MAX_CLIENTS];
		client_t	*cl;
		int			i;
		int			nameCount;
		int			clientCount;

		nameCount = 0;
		clientCount = sv_maxclients->integer;

		for ( i=0, cl=svs.clients ; i < clientCount; i++,cl++ ) {
			if ( !cl->state ) {
				continue;
			}
			if( i >= MAX_CLIENTS ) {
				break;
			}
			Q_strncpyz( names[nameCount], cl->name, sizeof(names[nameCount]) );
			Q_CleanStr( names[nameCount] );

			namesPtr[nameCount] = names[nameCount];

			nameCount++;
		}
		qsort( (void*)namesPtr, nameCount, sizeof( namesPtr[0] ), Com_strCompare );

		Field_CompletePlayerName( namesPtr, nameCount );
	}
}

/*
=================
SV_NetProfileDump_PrintProf
=================
*/
void SV_NetProfileDump_PrintProf(fileHandle_t file, netprofclient_t* netprofile)
{
    size_t totalPackets;
    char buffer[2048];

	totalPackets = netprofile->downstream.totalPackets + netprofile->upstream.totalPackets;

    Com_sprintf(
        buffer,
        sizeof(buffer),
        "%4i %4i %4i | %3i %3i %3i | %3i %3i %3i | %3i %3i %3i | %7i %7i %7i\n",
        netprofile->upstream.packetsPerSec,
        netprofile->downstream.packetsPerSec,
        netprofile->downstream.packetsPerSec + netprofile->upstream.packetsPerSec,
        netprofile->upstream.percentFragmented,
        netprofile->downstream.percentFragmented,
        (unsigned int)((float)(netprofile->downstream.numFragmented + netprofile->upstream.numFragmented) / totalPackets),
        netprofile->upstream.percentDropped,
        netprofile->downstream.percentDropped,
        (unsigned int)((float)(netprofile->downstream.numDropped + netprofile->upstream.numDropped) / totalPackets),
        netprofile->upstream.percentDropped,
        netprofile->downstream.percentDropped,
        (unsigned int)((float)(netprofile->downstream.totalBytesConnectionLess + netprofile->upstream.totalBytesConnectionLess) / (float)(netprofile->downstream.totalSize + netprofile->upstream.totalSize)),
        netprofile->upstream.bytesPerSec,
        netprofile->downstream.bytesPerSec,
        netprofile->downstream.bytesPerSec + netprofile->upstream.bytesPerSec
	);

    FS_Write(buffer, strlen(buffer), file);
}

/*
=================
SV_NetProfileDump_f
=================
*/
void SV_NetProfileDump_f(void)
{
	static fileHandle_t hFile = 0;
	client_t *client;
	int i;
	char buffer[2048];
	netprofclient_t netproftotal;

	if (!hFile) {
		hFile = FS_FOpenTextFileWrite_HomeData("netprofile.log");
        FS_ForceFlush(hFile);
        
		Com_sprintf(buffer, sizeof(buffer), "NetProfile.log\n\n");
        FS_Write(buffer, strlen(buffer), hFile);
		
		Com_sprintf(buffer, sizeof(buffer), "Log Format:\n");
        FS_Write(buffer, strlen(buffer), hFile);
		
		Com_sprintf(
            buffer,
			sizeof(buffer),
            "Source: Packets per Second In/Out/Total | %%Fragments In/Out/Total | %%Dropped In/Out/Total | %%OOB Data In/Out/Total"
            " | Data per Second In/Out/Total\n"
            "\n");
        FS_Write(buffer, strlen(buffer), hFile);
	}

	if (!sv_netprofile->integer) {
		return;
	}

#ifndef DEDICATED
    if (!com_cl_running->integer || com_sv_running->integer) {
#else
    if (com_sv_running->integer) {
#endif
		Com_sprintf(buffer, sizeof(buffer), "------------------\nServer Net Profile\n");
		FS_Write(buffer, strlen(buffer), hFile);
		SV_NET_CalcTotalNetProfile(&netproftotal, 1);

		Com_sprintf(buffer, sizeof(buffer), "Total:        ");
		FS_Write(buffer, strlen(buffer), hFile);
		SV_NetProfileDump_PrintProf(hFile, &netproftotal);

		Com_sprintf(buffer, sizeof(buffer), "Clientless:   ");
		FS_Write(buffer, strlen(buffer), hFile);
		SV_NetProfileDump_PrintProf(hFile, &svs.netprofile);

		for (i = 0; i < svs.iNumClients; i++) {
            client = &svs.clients[i];
            if (client->state != CS_ACTIVE || !client->gentity) {
                continue;
            }

			if (client->netchan.remoteAddress.type == NA_LOOPBACK) {
				Com_sprintf(buffer, sizeof(buffer), "#%2i-Loopback: ", i);
			} else {
				Com_sprintf(buffer, sizeof(buffer), "Client #%2i:   ", i);
			}

			FS_Write(buffer, strlen(buffer), hFile);
			SV_NetProfileDump_PrintProf(hFile, &client->netprofile);
		}
	}
#ifndef DEDICATED
	else if (com_cl_running->integer && cl_netprofile->integer) {
        Com_sprintf(buffer, sizeof(buffer), "------------------\nClient Net Profile\n");
        FS_Write(buffer, strlen(buffer), hFile);
        SV_NetProfileDump_PrintProf(hFile, &cls.netprofile);
	}
#endif
}

//===========================================================

/*
==================
SV_AddOperatorCommands
==================
*/
void SV_AddOperatorCommands(void) {
	static qboolean	initialized;

	if (initialized) {
		return;
	}
	initialized = qtrue;


	Cmd_AddCommand("kick", SV_Kick_f);
	Cmd_AddCommand("kickall", SV_KickAll_f);
	Cmd_AddCommand("kicknum", SV_KickNum_f);
	Cmd_AddCommand("clientkick", SV_KickNum_f); // Legacy command
	Cmd_AddCommand("clientkickr", SV_KickNum_f); // Legacy command with reason
	Cmd_AddCommand("kickr", SV_KickNum_f); // Legacy command with reason
	Cmd_AddCommand("status", SV_Status_f);
	Cmd_AddCommand("serverinfo", SV_Serverinfo_f);
	Cmd_AddCommand("systeminfo", SV_Systeminfo_f);
	Cmd_AddCommand("dumpuser", SV_DumpUser_f);
	Cmd_AddCommand("sectorlist", SV_SectorList_f);

	Cmd_AddCommand("killserver", SV_KillServer_f);

	if (com_dedicated->integer) {
		Cmd_AddCommand("say", SV_ConSay_f);
		Cmd_AddCommand("tell", SV_ConTell_f);
		Cmd_AddCommand("sayto", SV_ConSayto_f);
		Cmd_SetCommandCompletionFunc("sayto", (completionFunc_t)SV_CompletePlayerName);
	}

	Cmd_AddCommand("rehashbans", SV_RehashBans_f);
	Cmd_AddCommand("listbans", SV_ListBans_f);
	Cmd_AddCommand("banaddr", SV_BanAddr_f);
	Cmd_AddCommand("exceptaddr", SV_ExceptAddr_f);
	Cmd_AddCommand("bandel", SV_BanDel_f);
	Cmd_AddCommand("exceptdel", SV_ExceptDel_f);
	Cmd_AddCommand("flushbans", SV_FlushBans_f);

	// Added in 2.0
    Cmd_AddCommand("netprofiledump", SV_NetProfileDump_f);
}

/*
==================
SV_RemoveOperatorCommands
==================
*/
void SV_RemoveOperatorCommands(void) {
#if 0
	// removing these won't let the server start again

	Cmd_RemoveCommand("kick");
	Cmd_RemoveCommand("banUser");
	Cmd_RemoveCommand("banClient");
	Cmd_RemoveCommand("status");
	Cmd_RemoveCommand("serverinfo");
	Cmd_RemoveCommand("systeminfo");
	Cmd_RemoveCommand("dumpuser");
	Cmd_RemoveCommand("map_restart");
	Cmd_RemoveCommand("sectorlist");
	Cmd_RemoveCommand("say");
#endif
}
