/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Open-F.A.K.K.2 - the sound system's interface to the client, the client
 * game's imports and the interface (phase 7).
 *
 * The client calls S_Init once, S_Update every frame and S_Shutdown at the
 * end; the client game's sound imports (fc_cgame.cpp) and the interface's
 * (cl_ui.cpp) call the rest. Everything runs on the game thread.
 */
#ifndef SND_PUBLIC_H
#define SND_PUBLIC_H

#include "../qcommon/q_shared.h"
#include "snd_backend.h"

#ifdef __cplusplus
extern "C" {
#endif

void S_Init( void );
void S_Shutdown( void );
/* Once a client frame: msec of real time since the last call. paused holds
   the world's sounds (the game's pause); the interface's and music go on. */
void S_Update( int msec, qboolean paused );
/* Stops every sound and the music's songs (disconnect). */
void S_StopAllSounds( void );
/* Stops every sound but the music (the client game shuts down). */
void S_StopWorldSounds( void );
qboolean S_Started( void );

void S_BeginRegistration( void );
sfxHandle_t S_RegisterSound( const char *name );
void S_EndRegistration( void );

/* origin NULL: the sound follows entity entnum (S_UpdateEntity). volume and
   minDist below 0 take the sound's defaults from global/sound0.txt. */
void S_StartSound( const vec3_t origin, int entnum, int channel, sfxHandle_t sfx, float volume, float minDist );
/* A sound by name or global alias, played at the listener. */
void S_StartLocalSound( const char *name, int channel );
void S_StopSound( int entnum, int channel );
void S_ClearLoopingSounds( void );
void S_AddLoopingSound( const vec3_t origin, const vec3_t velocity, sfxHandle_t sfx, float volume, float minDist );
void S_Respatialize( int entnum, const vec3_t origin, vec3_t axis[ 3 ] );
void S_SetUnderwater( qboolean underwater );
void S_UpdateEntity( int entnum, const vec3_t origin, const vec3_t velocity, qboolean useListener );
void S_SetReverb( int reverbType, float reverbLevel );
void S_SetGlobalAmbientVolumeLevel( float volume );

/* The level's walls (PHASE, s_phasegeometry): 1 the game's collision model
   lowers the gain of sounds behind walls, down to s_occlusion; 2 PHASE's own
   occluders and early reflections. Read at level load, let go at its end. */
void S_LoadLevelGeometry( const char *bspName );
void S_FreeLevelGeometry( void );
/* Doors and platforms: each frame, the inline models ("*n") the snapshot
   holds, where their entities are. */
void S_ClearSubmodels( void );
void S_AddSubmodel( int submodel, int entnum, const vec3_t origin, const vec3_t angles );

void MUSIC_NewSoundtrack( const char *name );
void MUSIC_UpdateMood( int current, int fallback );
void MUSIC_UpdateVolume( float volume, float fadeTime );

/* --- tests ------------------------------------------------------------- */

/* A voice as the core sees it, for the snd_voices command and tests. */
typedef struct sndVoiceInfo_s {
	int   active;
	char  name[ MAX_QPATH ];
	int   entnum;
	int   channel;
	int   loop;        /* an S_AddLoopingSound voice */
	int   music;       /* one of the music's song voices */
	int   paused;
	float gain;
	float distanceGain;
	double time;       /* seconds played */
} sndVoiceInfo_t;

int  S_VoiceCount( void );
void S_VoiceInfo( int voice, sndVoiceInfo_t *out );
/* Loopback (s_loopback 1): the frames rendered since the last call, float,
   s_loopbackChannels interleaved; returns how many frames. */
int  S_TakeLoopback( float *out, int maxFrames );
/* T7.11: what the back end's objects hold for a voice (see snd_backend.h),
   and the core's state for it. Return 0 when the voice is idle. */
int  S_BackendReadBack( int voice, float origin[ 3 ], float *gain, int *state );
/* T7.14: what the back end's scene holds, and between the listener and a
   voice in the world. Returns 0 (scene counts still filled) if the voice
   has no source or the back end no geometry. */
int  S_OcclusionReadBack( int voice, sndOcclusionReadBack_t *out );
int  S_CoreVoiceState( int voice, float origin[ 3 ], float *gain, float *distanceGain, int *state, int *relative );
/* Backend counts: sources, buffers, underruns. */
void S_BackendStats( int *sources, int *buffers, int *underruns );
const char *S_BackendName( void );
/* Head-related rendering and head tracking as the back end has them. */
void S_SpatialState( int *hrtf, int *headTracking );
/* Music state: the playing song's mood and file, or "". */
const char *MUSIC_CurrentMood( void );
const char *MUSIC_CurrentFile( void );
float MUSIC_CurrentGain( void );
/* Moves the playing song to `seconds` before its end (tests). */
void MUSIC_SeekNearEnd( float seconds );

#ifdef __cplusplus
}
#endif

#endif
