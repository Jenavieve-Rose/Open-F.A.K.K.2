/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Open-F.A.K.K.2 - the sound back-end interface, snd_backend_t (chunk 7.1).
 *
 * The sound core (snd_main.cpp, snd_music.cpp) owns every decision: which
 * sound plays on which voice, its gain, where it is, when it stops, the
 * music's moods and fades, the reverb. Once a frame it hands the back end
 * the whole voice table, the listener and the environment; the back end
 * only carries that state out. So the game's sound logic is the same under
 * OpenAL Soft and PHASE (audit A7.6), and a test can compare what each back
 * end was given with what it did (T7.11).
 *
 * Coordinates are the game's: x forward, y left, z up, in game units. Each
 * back end converts to its own axes. Gains are linear, before distance
 * attenuation; the back end applies the documented curve (Ritual's Sound
 * System document): full volume up to minDist, then halved each time the
 * distance doubles, gain = minDist / max(distance, minDist).
 *
 * Threads: everything here is called from the game thread. A back end that
 * gets callbacks on a thread of its own (PHASE's stream completions) must
 * not take a lock the game thread holds (audit A7.1); it keeps atomics.
 */
#ifndef SND_BACKEND_H
#define SND_BACKEND_H

#ifdef __cplusplus
extern "C" {
#endif

#define SND_MAX_VOICES 160 /* the core's s_voices is at most this */

typedef enum {
	SND_VOICE_FREE,    /* silent, no sound */
	SND_VOICE_PLAYING,
	SND_VOICE_PAUSED
} sndVoiceState_t;

typedef struct sndVoice_s {
	sndVoiceState_t state;
	int   generation;  /* bumped each time a new sound starts on the voice */
	int   buffer;      /* a back-end buffer, or -1 for a stream */
	int   looping;     /* loop the buffer (or its loop block) until stopped */
	int   relative;    /* 2D: origin is relative to the listener (0,0,0) */
	int   world;       /* in the world: takes the reverb and underwater filter */
	float origin[ 3 ];
	float velocity[ 3 ];
	float gain;        /* linear, before distance attenuation */
	float minDist;     /* reference distance, game units */
	float pitch;
} sndVoice_t;

typedef struct sndListener_s {
	float origin[ 3 ];
	float forward[ 3 ];
	float up[ 3 ];
	float velocity[ 3 ];
	float gain;        /* master gain on everything */
} sndListener_t;

typedef struct sndEnvironment_s {
	int   reverbType;  /* EAX 2 environment, 0 (generic) to 25 (psychotic) */
	float reverbLevel; /* 0 (dry) to 1 */
	int   underwater;  /* the listener's head is under water */
	float reflections; /* early reflections off the level's walls, 0 to 1 (PHASE) */
	float phaseReverb; /* PHASE's late reverb on top of the EFX preset's level, 0 to 2 */
} sndEnvironment_t;

typedef struct sndOpenParams_s {
	const char *device;   /* device name, or "" for the system default */
	int   loopback;       /* render into memory for tests; no device */
	int   rate;           /* loopback rate; 0 lets the device choose */
	int   channels;       /* loopback channels, 1 or 2 */
	int   hrtf;           /* -1 automatic, 0 off, 1 on */
	int   headTracking;   /* follow the listener's head (PHASE, AirPods) */
	int   maxVoices;
	int   geometry;       /* geometric acoustics: the level's walls (PHASE) */
} sndOpenParams_t;

typedef struct sndBackendStats_s {
	int sources;          /* voices the back end holds a source for */
	int buffers;          /* buffers alive */
	int streamUnderruns;  /* times a stream ran dry before its end */
	int hrtf;             /* head-related (binaural) rendering is on */
	int headTracking;     /* the listener follows the head (PHASE) */
} sndBackendStats_t;

/* A level's walls (snd_geometry.h), for back ends with geometric acoustics.
   The materials are FAKK2's surface types (surfaceflags.h SURF_TYPE_*). */
typedef enum {
	SND_MAT_STONE,   /* no type given, and SURF_TYPE_ROCK */
	SND_MAT_WOOD,
	SND_MAT_METAL,
	SND_MAT_DIRT,
	SND_MAT_GRILL,
	SND_MAT_ORGANIC,
	SND_MAT_SQUISHY,
	SND_MAT_GLASS,   /* translucent and solid: windows */
	SND_MAT_COUNT
} sndMaterial_t;

typedef struct sndGeometryMesh_s {
	int                  submodel;  /* 0 the world; n the inline model "*n" */
	int                  numVerts;
	const float         *verts;     /* xyz, game units, in the model's space */
	int                  numTriangles;
	const int           *indexes;   /* three per triangle */
	const unsigned char *materials; /* sndMaterial_t per triangle */
} sndGeometryMesh_t;

typedef struct sndGeometry_s {
	int                      numMeshes;
	const sndGeometryMesh_t *meshes;
} sndGeometry_t;

/* Where an inline model's entity is this frame. */
typedef struct sndSubmodelPlace_s {
	int   submodel;
	int   entnum;      /* its entity: a sound on it is not occluded by it */
	float origin[ 3 ];
	float angles[ 3 ]; /* pitch, yaw, roll, degrees */
} sndSubmodelPlace_t;

/* What a back end's own objects hold about the walls between the listener
   and a voice (T7.14). */
typedef struct sndOcclusionReadBack_s {
	int occluders;      /* occluders in the back end's scene */
	int triangles;      /* their triangles */
	int crossed;        /* triangles the listener-to-voice segment crosses */
	int materials;      /* bit per sndMaterial_t among those crossed */
	int sceneObjects;   /* every object in the back end's scene: listener,
	                       sources, occluders (a leak shows here) */
	float reverbSend;   /* the voice's late-reverb send as the back end holds it */
} sndOcclusionReadBack_t;

typedef struct sndBackend_s {
	const char *name;

	int  ( *Open )( const sndOpenParams_t *params );
	void ( *Close )( void );
	const char *( *DeviceName )( void );
	/* The device was unplugged or the system default changed. */
	int  ( *Connected )( void );
	/* Moves to another output keeping every source and buffer; "" is the
	   system default. Returns 0 if the device could not be opened. */
	int  ( *Reopen )( const char *device );
	void ( *ListDevices )( void ( *each )( const char *name ) );

	/* Mono or stereo signed 16-bit frames. loopStart/loopEnd (frames) give
	   the block a looping voice repeats; -1 for the whole buffer. Returns a
	   buffer number >= 0, or -1. */
	int  ( *BufferCreate )( const short *samples, int frames, int channels, int rate, int loopStart, int loopEnd );
	void ( *BufferFree )( int buffer );

	/* The voice table, once a frame, after the core has decided everything. */
	void ( *Update )( const sndVoice_t *voices, int count, const sndListener_t *listener,
	                  const sndEnvironment_t *env );
	/* A playing voice has reached its end (one-shots and finished streams). */
	int  ( *VoiceDone )( int voice );
	/* Seconds of the voice's current sound played so far. */
	double ( *VoiceTime )( int voice );

	/* Streams: a voice whose buffer is -1 plays what is queued here. */
	void ( *StreamQueue )( int voice, const short *samples, int frames, int channels, int rate );
	int  ( *StreamQueued )( int voice );   /* frames queued, not yet played */
	void ( *StreamReset )( int voice );    /* drop what is queued */
	void ( *StreamEnd )( int voice );      /* nothing more will be queued */

	/* Loopback only: renders frames of float samples (channels interleaved). */
	int  ( *Render )( float *out, int frames );
	void ( *Stats )( sndBackendStats_t *out );
	/* What the back end's own objects now hold for a voice, read back from
	   them (T7.11): position in game units, gain as set (PHASE: with the
	   distance curve in it; OpenAL Soft: without, the library applies it),
	   and SND_VOICE_*. Returns 0 if the voice has nothing. */
	int  ( *ReadBack )( int voice, float origin[ 3 ], float *gain, int *state );

	/* Geometric acoustics (chunk 7.14); NULL where the back end has none
	   (OpenAL Soft). LoadGeometry replaces the level's walls (NULL: none);
	   the back end copies what it needs. PlaceSubmodels gives every inline
	   model seen this frame; those not given are taken out of the scene. */
	void ( *LoadGeometry )( const sndGeometry_t *geometry );
	void ( *PlaceSubmodels )( const sndSubmodelPlace_t *places, int count );
	int  ( *OcclusionReadBack )( int voice, sndOcclusionReadBack_t *out );
} sndBackend_t;

extern const sndBackend_t snd_openal;
#ifdef FAKK2_HAVE_PHASE
extern const sndBackend_t snd_phase;
#endif

#ifdef __cplusplus
}
#endif

#endif
