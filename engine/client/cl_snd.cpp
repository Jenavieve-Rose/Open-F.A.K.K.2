// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - the client's side of the sound system (phase 7).
#include "client.h"

// The file system calls this before it changes the search path; a sound
// playing from the old one must stop (Quake III's contract).
void S_ClearSoundBuffer( void )
{
	S_StopAllSounds();
}

// Doors, platforms and the other inline models ("*n") the last snapshot
// holds, where their entities are: PHASE's occluders follow them (chunk
// 7.14). The snapshot's positions, not the client game's interpolated ones;
// a door is a few units behind for a frame, which the ear does not notice.
void CL_SoundSubmodels( void )
{
	S_ClearSubmodels();
	if ( clc.state != CA_ACTIVE || !cl.snap.valid ) {
		return;
	}
	for ( int i = 0; i < cl.snap.numEntities; i++ ) {
		const entityState_t *es = &cl.parseEntities[ ( cl.snap.parseEntitiesNum + i ) & ( MAX_PARSE_ENTITIES - 1 ) ];
		if ( es->modelindex <= 0 || es->modelindex >= MAX_MODELS ) {
			continue;
		}
		const int offset = cl.gameState.stringOffsets[ CS_MODELS + es->modelindex ];
		if ( !offset ) {
			continue;
		}
		const char *model = cl.gameState.stringData + offset;
		if ( model[ 0 ] == '*' ) {
			S_AddSubmodel( atoi( model + 1 ), es->number, es->netorigin, es->netangles );
		}
	}
}

// s_liptrace 1 (tests: T6.11): each frame, every dialogue line playing on an
// entity, how far into it the sound is, and that entity's mouth controller
// as the last snapshot gave it (the game's actors drive bone controller 0,
// ACTOR_MOUTH_TAG, from the line's .lip levels):
//   liptrace <server time> <entity> <seconds into the line> <sound> <mouth tag> <mouth pitch>
void CL_SoundTrace( void )
{
	static cvar_t *s_liptrace;
	if ( !s_liptrace ) {
		s_liptrace = Cvar_Get( "s_liptrace", "0", CVAR_TEMP );
	}
	if ( !s_liptrace->integer || !cl.snap.valid ) {
		return;
	}
	for ( int v = 0; v < S_VoiceCount(); v++ ) {
		sndVoiceInfo_t info;
		S_VoiceInfo( v, &info );
		if ( !info.active || info.entnum < 0 || ( info.channel != 6 && info.channel != 7 ) ) {
			continue;
		}
		for ( int i = 0; i < cl.snap.numEntities; i++ ) {
			const entityState_t *es = &cl.parseEntities[ ( cl.snap.parseEntitiesNum + i ) & ( MAX_PARSE_ENTITIES - 1 ) ];
			if ( es->number == info.entnum ) {
				Com_Printf( "liptrace %d %d %.3f %s %d %.3f\n", cl.snap.serverTime, info.entnum, info.time, info.name,
				            es->bone_tag[ 0 ], es->bone_angles[ 0 ][ PITCH ] );
				break;
			}
		}
	}
}
