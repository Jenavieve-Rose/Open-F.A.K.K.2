/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Open-F.A.K.K.2 - the PHASE back end, macOS only (chunks 7.7 and 7.8).
 *
 * Apple's Physical Audio Spatialization Engine carries out the same voice
 * table the OpenAL Soft back end does (snd_backend.h); `s_backend phase` and
 * snd_restart choose it, and the core falls back to OpenAL Soft when it
 * cannot start. This file is the only one that sees PHASE or Objective-C
 * (audit A7.5).
 *
 *  - Each voice is a PHASE sound event. A voice in the world has a PHASE
 *    source of its own, played through a spatial mixer; a voice at the
 *    listener, or a stereo one, plays through a channel mixer. Every mixer
 *    has a gain parameter, set per event.
 *  - PHASE's own distance model is switched off (geometric spreading with
 *    rolloff 0) and the gain carries Ritual's curve, as OpenAL Soft's
 *    inverse-clamped model does: minDist / max(distance, minDist).
 *  - The game's EAX environment picks the nearest PHASE reverb preset; the
 *    game's reverb level is the late-reverb send of voices in the world.
 *  - Music streams through push-stream nodes; their completion handlers run
 *    on PHASE's thread and touch only atomics (audit A7.1).
 *  - s_hrtf: 1 always binaural, 0 always channel based, -1 PHASE decides
 *    (binaural on headphones). s_headtracking 1: the listener follows the
 *    head on AirPods that track it (macOS 15).
 *
 *  - Occlusion (chunk 7.14): by default (s_phasegeometry 1) the core lowers
 *    the gain of sounds behind walls from the game's collision model, and
 *    PHASE's world stays empty. s_phasegeometry 2 hands PHASE the walls:
 *  - Geometric acoustics (chunk 7.14, s_phasegeometry 2): the level's walls
 *    (snd_geometry.cpp) are PHASE occluders with materials from FAKK2's
 *    surface types, so a wall between the listener and a sound muffles it
 *    (direct-path transmission) and the walls near the listener give early
 *    reflections. Doors and platforms are occluders that follow their
 *    entities. Late reverb stays the EAX preset mapping: PHASE's late reverb
 *    is a preset, not computed from geometry, and the level designers' EAX
 *    areas already follow the rooms.
 *
 * Not carried over from OpenAL Soft: the underwater low-pass (PHASE has no
 * per-source filter), loopback rendering (PHASE renders only to a device),
 * and named output devices (PHASE follows the system output). A sound0.txt
 * loop block plays its loop segment from the start, without its lead-in.
 * docs/DEVIATIONS.md lists these.
 */
#import <AVFAudio/AVFAudio.h>
#import <Foundation/Foundation.h>
#import <ModelIO/ModelIO.h>
#import <PHASE/PHASE.h>

#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "AL/efx-presets.h" /* the EFX presets' levels, for the reverb send (macros and a struct only) */
#include "snd_backend.h"

/* the game's "full volume the entire level" distance (q_shared.h) */
#define PHASE_LEVEL_WIDE_MIN_DIST 10000.0f

/* the engine's printer; qcommon.h's ALIGN clashes with the system headers */
void Com_Printf( const char *fmt, ... ) __attribute__( ( format( printf, 1, 2 ) ) );

#define MAX_PHASE_BUFFERS 8192
#define UNITS_PER_METER   40.0f /* the game's units: about 40 to a metre */

typedef struct {
	PHASESoundEvent *event;
	PHASESource     *source;
	int              generation;
	int              started;
	int              paused;
	int              buffer;
	int              stream;
	int              streamEnd;
	int              streamRate;
	int              streamChannels;
	int              dry; /* counted an underrun for this dry spell */
	double           startedAt;
	double           pausedAt;
	double           pausedFor;
	atomic_int       done;
	atomic_int       playSerial; /* which start `done` belongs to */
	/* a stream's queued frames (low 32 bits) and which stream they belong to
	   (high 32 bits): a buffer of a stopped stream can report itself rendered
	   after the next stream has started, and must not count against it */
	_Atomic uint64_t streamQueue;
	/* what was last sent, read back by S_BackendReadBack (T7.11) */
	float            sentOrigin[ 3 ];
	float            sentGain;
	int              sentState;
} phaseVoice_t;

typedef struct {
	int        used;
	int        frames;
	int        channels;
	int        rate;
	int        loopStart;
	int        loopEnd;
	NSString  *asset;     /* the whole sound */
	NSString  *loopAsset; /* the loop block, when there is one */
	NSString  *events[ 2 ][ 2 ]; /* [spatial][looping] sound event assets */
} phaseBuffer_t;

static PHASEEngine                 *engine;
static PHASEListener               *listener;
static PHASESpatialMixerDefinition *spatialMixer;
static PHASEChannelMixerDefinition *monoMixer, *stereoMixer;
static NSString                    *spatialGainId, *monoGainId, *stereoGainId, *reverbSendId, *reflectionSendId;
static phaseVoice_t                 voices[ SND_MAX_VOICES ];
static phaseBuffer_t               *buffers;
static int                          bufferCount;
static int                          buffersAlive;
static atomic_int                   underruns;
static int                          reverbType = -1;
static NSMutableDictionary<NSString *, NSString *> *streamEvents; /* "rate/channels" -> asset */

/* the level's walls (chunk 7.14) */
typedef struct {
	PHASEOccluder *occluder;
	int            submodel;
	int            attached;
	int            seen;    /* placed this frame */
	float          place[ 6 ]; /* origin, angles last set */
	int            numTriangles;
	float         *corners; /* PHASE space, model's own: 9 floats a triangle, for the read-back */
	unsigned char *materials;
} phaseOccluder_t;

static int                    geometryOn; /* s_phasegeometry at Open */
static PHASEMaterial         *materials[ SND_MAT_COUNT ];
static phaseOccluder_t       *occluders;
static int                    occluderCount;
static int                    occluderTriangles;

static double Now( void )
{
	return [ NSDate timeIntervalSinceReferenceDate ];
}

/* game (x forward, y left, z up) to PHASE (x right, y up, -z forward), metres */
static simd_float3 ToPhase( const float *in )
{
	return simd_make_float3( -in[ 1 ] / UNITS_PER_METER, in[ 2 ] / UNITS_PER_METER, -in[ 0 ] / UNITS_PER_METER );
}

static simd_float4x4 Translation( simd_float3 p )
{
	simd_float4x4 m = matrix_identity_float4x4;
	m.columns[ 3 ]  = simd_make_float4( p, 1 );
	return m;
}

/* The nearest PHASE preset for each of the game's 26 EAX 2 environments. */
static PHASEReverbPreset PresetFor( int type )
{
	static const PHASEReverbPreset presets[ 26 ] = {
		PHASEReverbPresetMediumRoom,    /* generic */
		PHASEReverbPresetSmallRoom,     /* paddedcell */
		PHASEReverbPresetSmallRoom,     /* room */
		PHASEReverbPresetSmallRoom,     /* bathroom */
		PHASEReverbPresetMediumRoom,    /* livingroom */
		PHASEReverbPresetMediumChamber, /* stoneroom */
		PHASEReverbPresetLargeHall,     /* auditorium */
		PHASEReverbPresetLargeHall2,    /* concerthall */
		PHASEReverbPresetLargeChamber,  /* cave */
		PHASEReverbPresetLargeHall,     /* arena */
		PHASEReverbPresetCathedral,     /* hangar */
		PHASEReverbPresetMediumRoom,    /* carpetedhallway */
		PHASEReverbPresetMediumChamber, /* hallway */
		PHASEReverbPresetMediumChamber, /* stonecorridor */
		PHASEReverbPresetLargeRoom,     /* alley */
		PHASEReverbPresetLargeRoom2,    /* forest */
		PHASEReverbPresetLargeRoom2,    /* city */
		PHASEReverbPresetMediumHall3,   /* mountains */
		PHASEReverbPresetMediumHall,    /* quarry */
		PHASEReverbPresetLargeRoom2,    /* plain */
		PHASEReverbPresetLargeChamber,  /* parkinglot */
		PHASEReverbPresetMediumChamber, /* sewerpipe */
		PHASEReverbPresetMediumChamber, /* underwater */
		PHASEReverbPresetLargeHall2,    /* drugged */
		PHASEReverbPresetLargeHall2,    /* dizzy */
		PHASEReverbPresetCathedral,     /* psychotic */
	};
	return presets[ type >= 0 && type < 26 ? type : 0 ];
}

/* The master gain of the EFX preset of each environment, the level OpenAL
   Soft's reverb plays at (snd_openal.cpp). PHASE's presets carry no level of
   their own, so its send is scaled by the same gain: unscaled, the reverb
   played about 10 dB above OpenAL Soft's and buried short sounds (a door
   opening into a stone corridor). */
static float PresetGainFor( int type )
{
	static const EFXEAXREVERBPROPERTIES presets[ 26 ] = {
		EFX_REVERB_PRESET_GENERIC,       EFX_REVERB_PRESET_PADDEDCELL,     EFX_REVERB_PRESET_ROOM,
		EFX_REVERB_PRESET_BATHROOM,      EFX_REVERB_PRESET_LIVINGROOM,     EFX_REVERB_PRESET_STONEROOM,
		EFX_REVERB_PRESET_AUDITORIUM,    EFX_REVERB_PRESET_CONCERTHALL,    EFX_REVERB_PRESET_CAVE,
		EFX_REVERB_PRESET_ARENA,         EFX_REVERB_PRESET_HANGAR,         EFX_REVERB_PRESET_CARPETEDHALLWAY,
		EFX_REVERB_PRESET_HALLWAY,       EFX_REVERB_PRESET_STONECORRIDOR,  EFX_REVERB_PRESET_ALLEY,
		EFX_REVERB_PRESET_FOREST,        EFX_REVERB_PRESET_CITY,           EFX_REVERB_PRESET_MOUNTAINS,
		EFX_REVERB_PRESET_QUARRY,        EFX_REVERB_PRESET_PLAIN,          EFX_REVERB_PRESET_PARKINGLOT,
		EFX_REVERB_PRESET_SEWERPIPE,     EFX_REVERB_PRESET_UNDERWATER,     EFX_REVERB_PRESET_DRUGGED,
		EFX_REVERB_PRESET_DIZZY,         EFX_REVERB_PRESET_PSYCHOTIC,
	};
	return presets[ type >= 0 && type < 26 ? type : 0 ].flGain;
}

static void Report( NSError *error, const char *what )
{
	if ( error ) {
		Com_Printf( "PHASE: %s: %s\n", what, error.localizedDescription.UTF8String );
	}
}

static AVAudioFormat *FloatFormat( int rate, int channels )
{
	return [ [ AVAudioFormat alloc ] initStandardFormatWithSampleRate:rate channels:(AVAudioChannelCount)channels ];
}

/* --- the level's walls (chunk 7.14) --------------------------------------------- */

/* FAKK2's surface types onto PHASE's six material presets. PHASE's presets
   are wall constructions; each type takes the one nearest in mass and
   hardness. Metal is mostly sheet and plate in the levels: thin and hard,
   so glass; a grill lets most sound through, so cardboard. */
static PHASEMaterialPreset MaterialPresetFor( int material )
{
	switch ( material ) {
	case SND_MAT_WOOD: return PHASEMaterialPresetWood;
	case SND_MAT_METAL: return PHASEMaterialPresetGlass;
	case SND_MAT_DIRT: return PHASEMaterialPresetBrick;
	case SND_MAT_GRILL: return PHASEMaterialPresetCardboard;
	case SND_MAT_ORGANIC: return PHASEMaterialPresetBrick;
	case SND_MAT_SQUISHY: return PHASEMaterialPresetDrywall;
	case SND_MAT_GLASS: return PHASEMaterialPresetGlass;
	default: return PHASEMaterialPresetConcrete; /* stone, and untyped */
	}
}

/* Quake's AngleVectors: pitch, yaw, roll in degrees to forward, right, up. */
static void AngleVectors3( const float *angles, float *forward, float *right, float *up )
{
	const double d2r = M_PI / 180.0;
	const double sy = sin( angles[ 1 ] * d2r ), cy = cos( angles[ 1 ] * d2r );
	const double sp = sin( angles[ 0 ] * d2r ), cp = cos( angles[ 0 ] * d2r );
	const double sr = sin( angles[ 2 ] * d2r ), cr = cos( angles[ 2 ] * d2r );
	forward[ 0 ] = (float)( cp * cy );
	forward[ 1 ] = (float)( cp * sy );
	forward[ 2 ] = (float)( -sp );
	right[ 0 ]   = (float)( -sr * sp * cy + cr * sy );
	right[ 1 ]   = (float)( -sr * sp * sy - cr * cy );
	right[ 2 ]   = (float)( -sr * cp );
	up[ 0 ]      = (float)( cr * sp * cy + sr * sy );
	up[ 1 ]      = (float)( cr * sp * sy - sr * cy );
	up[ 2 ]      = (float)( cr * cp );
}

/* a game direction to PHASE's axes, unscaled */
static simd_float3 DirToPhase( const float *v )
{
	return simd_make_float3( -v[ 1 ], v[ 2 ], -v[ 0 ] );
}

/* An entity's origin and angles as a PHASE transform of its model's space. */
static simd_float4x4 PlaceTransform( const float *origin, const float *angles )
{
	float f[ 3 ], r[ 3 ], u[ 3 ];
	AngleVectors3( angles, f, r, u );
	const float back[ 3 ] = { -f[ 0 ], -f[ 1 ], -f[ 2 ] };
	simd_float4x4 m;
	/* PHASE x is the game's -y (right), y is z (up), z is -x (back) */
	m.columns[ 0 ] = simd_make_float4( DirToPhase( r ), 0 );
	m.columns[ 1 ] = simd_make_float4( DirToPhase( u ), 0 );
	m.columns[ 2 ] = simd_make_float4( DirToPhase( back ), 0 );
	m.columns[ 3 ] = simd_make_float4( ToPhase( origin ), 1 );
	return m;
}

static void FreeOccluders( void )
{
	for ( int i = 0; i < occluderCount; i++ ) {
		phaseOccluder_t *o = &occluders[ i ];
		if ( o->occluder && o->attached ) {
			[ engine.rootObject removeChild:o->occluder ];
		}
		o->occluder = nil;
		free( o->corners );
		free( o->materials );
	}
	free( occluders );
	occluders         = NULL;
	occluderCount     = 0;
	occluderTriangles = 0;
}

/* One model's triangles as an occluder: a ModelIO mesh with a submesh per
   material, each submesh taking its PHASE material. */
static PHASEOccluder *MakeOccluder( const sndGeometryMesh_t *m, phaseOccluder_t *o )
{
	MDLMeshBufferDataAllocator *alloc = [ [ MDLMeshBufferDataAllocator alloc ] init ];
	NSMutableData              *vdata = [ NSMutableData dataWithLength:(NSUInteger)m->numVerts * 3 * sizeof( float ) ];
	float                      *v     = vdata.mutableBytes;
	for ( int i = 0; i < m->numVerts; i++ ) {
		const simd_float3 p = ToPhase( &m->verts[ i * 3 ] );
		v[ i * 3 + 0 ]      = p.x;
		v[ i * 3 + 1 ]      = p.y;
		v[ i * 3 + 2 ]      = p.z;
	}
	o->corners   = malloc( (size_t)m->numTriangles * 9 * sizeof( float ) );
	o->materials = malloc( (size_t)m->numTriangles );
	if ( !o->corners || !o->materials ) {
		return nil;
	}
	for ( int t = 0; t < m->numTriangles; t++ ) {
		for ( int c = 0; c < 3; c++ ) {
			memcpy( &o->corners[ t * 9 + c * 3 ], &v[ m->indexes[ t * 3 + c ] * 3 ], 3 * sizeof( float ) );
		}
		o->materials[ t ] = m->materials[ t ];
	}
	o->numTriangles = m->numTriangles;

	id<MDLMeshBuffer>    vertexBuffer = [ alloc newBufferWithData:vdata type:MDLMeshBufferTypeVertex ];
	MDLVertexDescriptor *descriptor   = [ [ MDLVertexDescriptor alloc ] init ];
	descriptor.attributes[ 0 ] = [ [ MDLVertexAttribute alloc ] initWithName:MDLVertexAttributePosition
	                                                                   format:MDLVertexFormatFloat3
	                                                                   offset:0
	                                                              bufferIndex:0 ];
	descriptor.layouts[ 0 ] = [ [ MDLVertexBufferLayout alloc ] initWithStride:3 * sizeof( float ) ];

	NSMutableArray<MDLSubmesh *>    *submeshes = [ NSMutableArray array ];
	NSMutableArray<PHASEMaterial *> *mats      = [ NSMutableArray array ];
	for ( int mat = 0; mat < SND_MAT_COUNT; mat++ ) {
		NSMutableData *idata = [ NSMutableData data ];
		for ( int t = 0; t < m->numTriangles; t++ ) {
			if ( m->materials[ t ] == mat ) {
				const uint32_t tri[ 3 ] = { (uint32_t)m->indexes[ t * 3 ], (uint32_t)m->indexes[ t * 3 + 1 ],
					                        (uint32_t)m->indexes[ t * 3 + 2 ] };
				[ idata appendBytes:tri length:sizeof( tri ) ];
			}
		}
		if ( idata.length == 0 ) {
			continue;
		}
		id<MDLMeshBuffer> indexBuffer = [ alloc newBufferWithData:idata type:MDLMeshBufferTypeIndex ];
		[ submeshes addObject:[ [ MDLSubmesh alloc ] initWithIndexBuffer:indexBuffer
		                                                       indexCount:idata.length / sizeof( uint32_t )
		                                                        indexType:MDLIndexBitDepthUInt32
		                                                     geometryType:MDLGeometryTypeTriangles
		                                                         material:nil ] ];
		[ mats addObject:materials[ mat ] ];
	}
	if ( submeshes.count == 0 ) {
		return nil;
	}
	MDLMesh *mesh = [ [ MDLMesh alloc ] initWithVertexBuffer:vertexBuffer
	                                             vertexCount:(NSUInteger)m->numVerts
	                                              descriptor:descriptor
	                                               submeshes:submeshes ];
	PHASEShape *shape = [ [ PHASEShape alloc ] initWithEngine:engine mesh:mesh materials:mats ];
	return [ [ PHASEOccluder alloc ] initWithEngine:engine shapes:@[ shape ] ];
}

static int Attach( phaseOccluder_t *o )
{
	NSError *error = nil;
	if ( o->attached ) {
		return 1;
	}
	if ( ![ engine.rootObject addChild:o->occluder error:&error ] ) {
		Report( error, "occluder" );
		return 0;
	}
	o->attached = 1;
	return 1;
}

static void PH_LoadGeometry( const sndGeometry_t *g )
{
	if ( !engine ) {
		return;
	}
	@autoreleasepool {
		FreeOccluders();
		if ( !geometryOn || !g || g->numMeshes <= 0 ) {
			return;
		}
		const double start = Now();
		occluders          = calloc( (size_t)g->numMeshes, sizeof( phaseOccluder_t ) );
		if ( !occluders ) {
			return;
		}
		for ( int i = 0; i < g->numMeshes; i++ ) {
			const sndGeometryMesh_t *m = &g->meshes[ i ];
			phaseOccluder_t         *o = &occluders[ occluderCount ];
			o->submodel                = m->submodel;
			o->occluder                = MakeOccluder( m, o );
			if ( !o->occluder ) {
				free( o->corners );
				free( o->materials );
				memset( (void *)o, 0, sizeof( *o ) );
				continue;
			}
			o->occluder.transform = matrix_identity_float4x4;
			occluderCount++;
			occluderTriangles += o->numTriangles;
			/* the world is always there; a mover waits until its entity is seen */
			if ( m->submodel == 0 ) {
				Attach( o );
			}
		}
		Com_Printf( "PHASE: %d occluders, %d triangles (%.1f ms)\n", occluderCount, occluderTriangles,
		            ( Now() - start ) * 1000.0 );
	}
}

static void PH_PlaceSubmodels( const sndSubmodelPlace_t *places, int count )
{
	if ( !engine || !occluderCount ) {
		return;
	}
	@autoreleasepool {
		for ( int i = 0; i < occluderCount; i++ ) {
			occluders[ i ].seen = occluders[ i ].submodel == 0;
		}
		for ( int p = 0; p < count; p++ ) {
			const sndSubmodelPlace_t *place = &places[ p ];
			for ( int i = 0; i < occluderCount; i++ ) {
				phaseOccluder_t *o = &occluders[ i ];
				if ( o->submodel != place->submodel || place->submodel == 0 ) {
					continue;
				}
				o->seen = 1;
				float now[ 6 ];
				memcpy( now, place->origin, sizeof( place->origin ) );
				memcpy( now + 3, place->angles, sizeof( place->angles ) );
				if ( !o->attached || memcmp( now, o->place, sizeof( now ) ) ) {
					o->occluder.transform = PlaceTransform( place->origin, place->angles );
					memcpy( o->place, now, sizeof( now ) );
				}
				Attach( o );
				break;
			}
		}
		/* gone from the snapshot: out of the scene */
		for ( int i = 0; i < occluderCount; i++ ) {
			phaseOccluder_t *o = &occluders[ i ];
			if ( !o->seen && o->attached ) {
				[ engine.rootObject removeChild:o->occluder ];
				o->attached = 0;
			}
		}
	}
}

/* Moller-Trumbore: does the segment a->b cross the triangle? */
static int SegmentCrosses( simd_float3 a, simd_float3 b, const float *tri )
{
	const simd_float3 p0 = simd_make_float3( tri[ 0 ], tri[ 1 ], tri[ 2 ] );
	const simd_float3 e1 = simd_make_float3( tri[ 3 ], tri[ 4 ], tri[ 5 ] ) - p0;
	const simd_float3 e2 = simd_make_float3( tri[ 6 ], tri[ 7 ], tri[ 8 ] ) - p0;
	const simd_float3 d  = b - a;
	const simd_float3 h  = simd_cross( d, e2 );
	const float       det = simd_dot( e1, h );
	if ( fabsf( det ) < 1e-9f ) {
		return 0;
	}
	const float       inv = 1.0f / det;
	const simd_float3 s   = a - p0;
	const float       u   = inv * simd_dot( s, h );
	if ( u < 0 || u > 1 ) {
		return 0;
	}
	const simd_float3 q = simd_cross( s, e1 );
	const float       w = inv * simd_dot( d, q );
	if ( w < 0 || u + w > 1 ) {
		return 0;
	}
	const float t = inv * simd_dot( e2, q );
	return t > 1e-4f && t < 1 - 1e-4f;
}

/* The walls between the listener and a voice, from PHASE's own objects: the
   occluders in its scene and their world transforms, the listener's and the
   source's. The triangles are the ones each occluder was made from. */
static int PH_OcclusionReadBack( int voice, sndOcclusionReadBack_t *out )
{
	memset( out, 0, sizeof( *out ) );
	if ( !engine ) {
		return 0;
	}
	@autoreleasepool {
		NSArray<PHASEObject *> *scene = engine.rootObject.children;
		out->sceneObjects             = (int)scene.count;
		for ( int i = 0; i < occluderCount; i++ ) {
			if ( [ scene containsObject:occluders[ i ].occluder ] ) {
				out->occluders++;
				out->triangles += occluders[ i ].numTriangles;
			}
		}
		const phaseVoice_t *pv = &voices[ voice ];
		if ( pv->event ) {
			PHASEMetaParameter *send = pv->event.metaParameters[ reverbSendId ];
			out->reverbSend          = send ? [ send.value floatValue ] : 0;
		}
		if ( !pv->source ) {
			return 0;
		}
		const simd_float4 l = listener.worldTransform.columns[ 3 ];
		const simd_float4 s = pv->source.worldTransform.columns[ 3 ];
		for ( int i = 0; i < occluderCount; i++ ) {
			const phaseOccluder_t *o = &occluders[ i ];
			if ( ![ scene containsObject:o->occluder ] ) {
				continue;
			}
			const simd_float4x4 inv = simd_inverse( o->occluder.worldTransform );
			const simd_float3   a   = simd_mul( inv, l ).xyz;
			const simd_float3   b   = simd_mul( inv, s ).xyz;
			for ( int t = 0; t < o->numTriangles; t++ ) {
				if ( SegmentCrosses( a, b, &o->corners[ t * 9 ] ) ) {
					out->crossed++;
					out->materials |= 1 << o->materials[ t ];
				}
			}
		}
	}
	return 1;
}

/* --- opening and closing ----------------------------------------------------- */

static int PH_Open( const sndOpenParams_t *p )
{
	if ( p->loopback ) {
		return 0;
	}
	@autoreleasepool {
		NSError *error = nil;
		engine = [ [ PHASEEngine alloc ] initWithUpdateMode:PHASEUpdateModeAutomatic ];
		if ( !engine ) {
			return 0;
		}
		engine.unitsPerMeter            = 1.0;
		engine.outputSpatializationMode = p->hrtf > 0   ? PHASESpatializationModeAlwaysUseBinaural
		                                  : p->hrtf == 0 ? PHASESpatializationModeAlwaysUseChannelBased
		                                                 : PHASESpatializationModeAutomatic;
		engine.defaultReverbPreset = PHASEReverbPresetNone;

		listener = [ [ PHASEListener alloc ] initWithEngine:engine ];
		listener.transform = matrix_identity_float4x4;
		if ( ![ engine.rootObject addChild:listener error:&error ] ) {
			Report( error, "listener" );
			engine = nil;
			return 0;
		}
		if ( p->headTracking ) {
			if ( @available( macOS 15.0, * ) ) {
				listener.automaticHeadTrackingFlags = PHASEAutomaticHeadTrackingFlagOrientation;
			} else {
				Com_Printf( "PHASE: head tracking needs macOS 15\n" );
			}
		}

		/* the spatial mixer: direct path (through the occluders, when there
		   are some), early reflections off them, late reverb; no distance model */
		geometryOn = p->geometry;
		PHASESpatialPipelineFlags flags = PHASESpatialPipelineFlagDirectPathTransmission | PHASESpatialPipelineFlagLateReverb;
		if ( geometryOn ) {
			flags |= PHASESpatialPipelineFlagEarlyReflections;
			for ( int m = 0; m < SND_MAT_COUNT; m++ ) {
				materials[ m ] = [ [ PHASEMaterial alloc ] initWithEngine:engine preset:MaterialPresetFor( m ) ];
			}
		}
		PHASESpatialPipeline *pipeline = [ [ PHASESpatialPipeline alloc ] initWithFlags:flags ];
		reflectionSendId               = @"fakk2.reflectionSend";
		if ( geometryOn ) {
			pipeline.entries[ PHASESpatialCategoryEarlyReflections ].sendLevelMetaParameterDefinition =
			    [ [ PHASENumberMetaParameterDefinition alloc ] initWithValue:0 minimum:0 maximum:1 identifier:reflectionSendId ];
		}
		reverbSendId = @"fakk2.reverbSend";
		pipeline.entries[ PHASESpatialCategoryLateReverb ].sendLevelMetaParameterDefinition =
		    [ [ PHASENumberMetaParameterDefinition alloc ] initWithValue:0 minimum:0 maximum:1 identifier:reverbSendId ];
		spatialMixer = [ [ PHASESpatialMixerDefinition alloc ] initWithSpatialPipeline:pipeline ];
		PHASEGeometricSpreadingDistanceModelParameters *none = [ [ PHASEGeometricSpreadingDistanceModelParameters alloc ] init ];
		none.rolloffFactor                  = 0;
		spatialMixer.distanceModelParameters = none;
		spatialGainId                       = @"fakk2.spatialGain";
		spatialMixer.gainMetaParameterDefinition =
		    [ [ PHASENumberMetaParameterDefinition alloc ] initWithValue:1 minimum:0 maximum:4 identifier:spatialGainId ];

		monoMixer = [ [ PHASEChannelMixerDefinition alloc ]
		    initWithChannelLayout:[ [ AVAudioChannelLayout alloc ] initWithLayoutTag:kAudioChannelLayoutTag_Mono ] ];
		monoGainId = @"fakk2.monoGain";
		monoMixer.gainMetaParameterDefinition =
		    [ [ PHASENumberMetaParameterDefinition alloc ] initWithValue:1 minimum:0 maximum:4 identifier:monoGainId ];
		stereoMixer = [ [ PHASEChannelMixerDefinition alloc ]
		    initWithChannelLayout:[ [ AVAudioChannelLayout alloc ] initWithLayoutTag:kAudioChannelLayoutTag_Stereo ] ];
		stereoGainId = @"fakk2.stereoGain";
		stereoMixer.gainMetaParameterDefinition =
		    [ [ PHASENumberMetaParameterDefinition alloc ] initWithValue:1 minimum:0 maximum:4 identifier:stereoGainId ];

		if ( ![ engine startAndReturnError:&error ] ) {
			Report( error, "start" );
			engine   = nil;
			listener = nil;
			return 0;
		}
		buffers      = calloc( MAX_PHASE_BUFFERS, sizeof( phaseBuffer_t ) );
		bufferCount  = 0;
		buffersAlive = 0;
		atomic_store( &underruns, 0 );
		reverbType   = -1;
		streamEvents = [ NSMutableDictionary dictionary ];
		memset( voices, 0, sizeof( voices ) );
		/* Open-F.A.K.K.2: what PHASE started with, always printed (console
		   and log), whatever com_verbose says. */
		Com_Printf( "----- [PHASE] initialized -----\n" );
		Com_Printf( "[PHASE] output: the system output (PHASE follows macOS)\n" );
		Com_Printf( "[PHASE] spatialization: %s\n",
		            p->hrtf > 0 ? "binaural (always)" : p->hrtf == 0 ? "channel based (always)" : "automatic" );
		Com_Printf( "[PHASE] head tracking: %s\n", p->headTracking ? "requested" : "off" );
		Com_Printf( "[PHASE] pipeline: direct path, late reverb%s\n",
		            geometryOn ? ", early reflections, level walls as occluders" : "" );
		Com_Printf( "[PHASE] buffers: up to %d\n", MAX_PHASE_BUFFERS );
		Com_Printf( "-------------------------------\n" );
		return 1;
	}
}

static void StopVoice( phaseVoice_t *v )
{
	if ( v->event ) {
		[ v->event stopAndInvalidate ];
		v->event = nil;
	}
	if ( v->source ) {
		[ engine.rootObject removeChild:v->source ];
		v->source = nil;
	}
	v->started   = 0;
	v->paused    = 0;
	v->stream    = 0;
	v->streamEnd = 0;
	v->dry       = 0;
	v->sentState = SND_VOICE_FREE;
	atomic_fetch_add( &v->playSerial, 1 ); /* a late completion of the stopped event is ignored */
	atomic_store( &v->done, 0 );
	/* a new stream serial, no frames */
	atomic_store( &v->streamQueue, ( ( atomic_load( &v->streamQueue ) >> 32 ) + 1 ) << 32 );
}

static void PH_Close( void )
{
	if ( !engine ) {
		return;
	}
	@autoreleasepool {
		for ( int i = 0; i < SND_MAX_VOICES; i++ ) {
			StopVoice( &voices[ i ] );
		}
		for ( int i = 0; i < bufferCount; i++ ) {
			buffers[ i ].asset     = nil;
			buffers[ i ].loopAsset = nil;
			for ( int a = 0; a < 2; a++ ) {
				for ( int b = 0; b < 2; b++ ) {
					buffers[ i ].events[ a ][ b ] = nil;
				}
			}
		}
		free( buffers );
		buffers = NULL;
		FreeOccluders();
		for ( int m = 0; m < SND_MAT_COUNT; m++ ) {
			materials[ m ] = nil;
		}
		[ engine stop ];
		listener     = nil;
		spatialMixer = nil;
		monoMixer    = nil;
		stereoMixer  = nil;
		streamEvents = nil;
		engine       = nil;
	}
}

static const char *PH_DeviceName( void )
{
	return "the system output (PHASE)";
}

static int PH_Connected( void )
{
	return 1; /* PHASE follows the system's output by itself */
}

static int PH_Reopen( const char *device )
{
	return !device || !device[ 0 ];
}

static void PH_ListDevices( void ( *each )( const char *name ) )
{
	each( "the system output (PHASE follows it)" );
}

/* --- buffers ------------------------------------------------------------------- */

static NSString *RegisterFrames( const short *samples, int first, int frames, int channels, int rate, NSString *name )
{
	NSError       *error  = nil;
	AVAudioFormat *format = FloatFormat( rate, channels );
	/* deinterleaved float: each channel's frames in turn */
	NSMutableData *data = [ NSMutableData dataWithLength:(NSUInteger)frames * (NSUInteger)channels * sizeof( float ) ];
	float         *out  = data.mutableBytes;
	for ( int c = 0; c < channels; c++ ) {
		for ( int f = 0; f < frames; f++ ) {
			out[ c * frames + f ] = samples[ ( first + f ) * channels + c ] / 32768.0f;
		}
	}
	PHASESoundAsset *asset = [ engine.assetRegistry registerSoundAssetWithData:data
	                                                                identifier:name
	                                                                    format:format
	                                                         normalizationMode:PHASENormalizationModeNone
	                                                                     error:&error ];
	if ( !asset ) {
		Report( error, "sound asset" );
		return nil;
	}
	return asset.identifier;
}

static int PH_BufferCreate( const short *samples, int frames, int channels, int rate, int loopStart, int loopEnd )
{
	if ( !engine || frames <= 0 ) {
		return -1;
	}
	@autoreleasepool {
		int slot = 0;
		while ( slot < bufferCount && buffers[ slot ].used ) {
			slot++;
		}
		if ( slot == MAX_PHASE_BUFFERS ) {
			return -1;
		}
		static unsigned serial;
		phaseBuffer_t  *b = &buffers[ slot ];
		memset( (void *)b, 0, sizeof( *b ) );
		serial++;
		b->asset = RegisterFrames( samples, 0, frames, channels, rate, [ NSString stringWithFormat:@"b%u", serial ] );
		if ( !b->asset ) {
			return -1;
		}
		if ( loopStart >= 0 || loopEnd >= 0 ) {
			const int from = loopStart > 0 ? loopStart : 0;
			const int to   = loopEnd > 0 ? loopEnd : frames;
			if ( from < to && to <= frames ) {
				b->loopAsset = RegisterFrames( samples, from, to - from, channels, rate,
				                               [ NSString stringWithFormat:@"b%u.loop", serial ] );
			}
		}
		b->used      = 1;
		b->frames    = frames;
		b->channels  = channels;
		b->rate      = rate;
		b->loopStart = loopStart;
		b->loopEnd   = loopEnd;
		if ( slot == bufferCount ) {
			bufferCount++;
		}
		buffersAlive++;
		return slot;
	}
}

static void Unregister( NSString *identifier )
{
	if ( identifier ) {
		[ engine.assetRegistry unregisterAssetWithIdentifier:identifier completion:nil ];
	}
}

static void PH_BufferFree( int buffer )
{
	if ( !engine || buffer < 0 || buffer >= bufferCount || !buffers[ buffer ].used ) {
		return;
	}
	@autoreleasepool {
		for ( int i = 0; i < SND_MAX_VOICES; i++ ) {
			if ( voices[ i ].event && !voices[ i ].stream && voices[ i ].buffer == buffer ) {
				StopVoice( &voices[ i ] );
			}
		}
		phaseBuffer_t *b = &buffers[ buffer ];
		for ( int a = 0; a < 2; a++ ) {
			for ( int l = 0; l < 2; l++ ) {
				Unregister( b->events[ a ][ l ] );
				b->events[ a ][ l ] = nil;
			}
		}
		Unregister( b->loopAsset );
		Unregister( b->asset );
		b->asset     = nil;
		b->loopAsset = nil;
		b->used      = 0;
		buffersAlive--;
	}
}

/* The sound event asset that plays buffer b, spatial or not, once or looping. */
static NSString *EventAsset( phaseBuffer_t *b, int spatial, int looping )
{
	if ( b->events[ spatial ][ looping ] ) {
		return b->events[ spatial ][ looping ];
	}
	NSError              *error = nil;
	PHASEMixerDefinition *mixer = spatial ? (PHASEMixerDefinition *)spatialMixer
	                              : b->channels == 2 ? (PHASEMixerDefinition *)stereoMixer
	                                                 : (PHASEMixerDefinition *)monoMixer;
	NSString *sound = looping && b->loopAsset ? b->loopAsset : b->asset;
	PHASESamplerNodeDefinition *node = [ [ PHASESamplerNodeDefinition alloc ] initWithSoundAssetIdentifier:sound
	                                                                                       mixerDefinition:mixer ];
	node.playbackMode = looping ? PHASEPlaybackModeLooping : PHASEPlaybackModeOneShot;
	node.cullOption   = PHASECullOptionDoNotCull;
	NSString *name = [ NSString stringWithFormat:@"%@.%c%c", b->asset, spatial ? 's' : 'c', looping ? 'l' : 'o' ];
	PHASESoundEventNodeAsset *asset = [ engine.assetRegistry registerSoundEventAssetWithRootNode:node
	                                                                                  identifier:name
	                                                                                       error:&error ];
	if ( !asset ) {
		Report( error, "sound event asset" );
		return nil;
	}
	b->events[ spatial ][ looping ] = asset.identifier;
	return asset.identifier;
}

/* --- voices -------------------------------------------------------------------- */

static double DistanceGain( const sndVoice_t *v, const sndListener_t *l )
{
	if ( v->relative ) {
		return 1.0;
	}
	const double dx = v->origin[ 0 ] - l->origin[ 0 ], dy = v->origin[ 1 ] - l->origin[ 1 ],
	             dz = v->origin[ 2 ] - l->origin[ 2 ];
	const double d   = sqrt( dx * dx + dy * dy + dz * dz );
	const double ref = v->minDist > 0 ? v->minDist : 1.0;
	return d <= ref ? 1.0 : ref / d;
}

static NSString *GainIdFor( const phaseVoice_t *pv, int channels )
{
	if ( pv->source ) {
		return spatialGainId;
	}
	return channels == 2 ? stereoGainId : monoGainId;
}

static int StartEvent( int index, phaseVoice_t *pv, NSString *asset, int spatial )
{
	NSError              *error  = nil;
	PHASEMixerParameters *params = [ [ PHASEMixerParameters alloc ] init ];
	if ( spatial ) {
		pv->source = [ [ PHASESource alloc ] initWithEngine:engine ];
		if ( ![ engine.rootObject addChild:pv->source error:&error ] ) {
			Report( error, "source" );
			pv->source = nil;
			return 0;
		}
		[ params addSpatialMixerParametersWithIdentifier:spatialMixer.identifier source:pv->source listener:listener ];
	}
	pv->event = [ [ PHASESoundEvent alloc ] initWithEngine:engine assetIdentifier:asset mixerParameters:params error:&error ];
	if ( !pv->event ) {
		Report( error, "sound event" );
		StopVoice( pv );
		return 0;
	}
	(void)index;
	return 1;
}

static int QueuedFrames( phaseVoice_t *pv )
{
	return (int)(int32_t)(uint32_t)atomic_load( &pv->streamQueue );
}

static void Play( phaseVoice_t *pv )
{
	phaseVoice_t *target = pv;
	/* a stopped event's completion can come after the voice has started its
	   next sound; it must not end that one */
	const int serial = atomic_fetch_add( &target->playSerial, 1 ) + 1;
	atomic_store( &target->done, 0 );
	[ pv->event startWithCompletion:^( PHASESoundEventStartHandlerReason reason ) {
		/* PHASE's thread: atomics, nothing else */
		if ( atomic_load( &target->playSerial ) == serial ) {
			atomic_store( &target->done, 1 );
		}
		(void)reason;
	} ];
	pv->started   = 1;
	pv->startedAt = Now();
	pv->pausedFor = 0;
}

static void PH_Update( const sndVoice_t *table, int count, const sndListener_t *l, const sndEnvironment_t *env )
{
	if ( !engine ) {
		return;
	}
	@autoreleasepool {
		/* the listener: position and orientation */
		const simd_float3 fwd = simd_normalize( ToPhase( l->forward ) );
		const simd_float3 up  = simd_normalize( ToPhase( l->up ) );
		const simd_float3 right = simd_cross( fwd, up );
		simd_float4x4     m;
		m.columns[ 0 ] = simd_make_float4( right, 0 );
		m.columns[ 1 ] = simd_make_float4( up, 0 );
		m.columns[ 2 ] = simd_make_float4( -fwd, 0 );
		m.columns[ 3 ] = simd_make_float4( ToPhase( l->origin ), 1 );
		listener.transform = m;
		listener.gain      = l->gain;
		if ( env->reverbType != reverbType ) {
			engine.defaultReverbPreset = env->reverbLevel > 0 ? PresetFor( env->reverbType ) : PHASEReverbPresetNone;
			reverbType                 = env->reverbType;
		}

		for ( int i = 0; i < count; i++ ) {
			const sndVoice_t *v  = &table[ i ];
			phaseVoice_t     *pv = &voices[ i ];
			if ( v->state == SND_VOICE_FREE ) {
				if ( pv->event || pv->source ) {
					StopVoice( pv );
				}
				pv->generation = -1;
				continue;
			}
			int channels = 1;
			if ( pv->generation != v->generation ) {
				if ( v->buffer >= 0 ) {
					StopVoice( pv );
					if ( v->buffer >= bufferCount || !buffers[ v->buffer ].used ) {
						pv->generation = v->generation;
						continue;
					}
					phaseBuffer_t *b       = &buffers[ v->buffer ];
					/* a level-wide sound (the game's LEVEL_WIDE_MIN_DIST: script
					   dialogue, the intro's narrator) is meant to be heard the
					   same everywhere, as retail's Miles played it; with the
					   level's walls on it would be occluded from wherever its
					   entity stands (the intro's narrator, outside the level,
					   cut out as the camera moved), so it plays unplaced */
					const int      levelWide = geometryOn && v->minDist >= PHASE_LEVEL_WIDE_MIN_DIST;
					const int      spatial   = !v->relative && b->channels == 1 && !levelWide;
					NSString      *asset   = EventAsset( b, spatial, v->looping ? 1 : 0 );
					if ( !asset || !StartEvent( i, pv, asset, spatial ) ) {
						pv->generation = v->generation;
						continue;
					}
					pv->buffer = v->buffer;
				}
				/* a stream's event was made by its first StreamQueue */
				pv->generation = v->generation;
				pv->started    = 0;
			}
			if ( !pv->event ) {
				continue;
			}
			channels = pv->stream ? pv->streamChannels : ( pv->buffer >= 0 ? buffers[ pv->buffer ].channels : 1 );
			const double gain = v->gain * DistanceGain( v, l );
			if ( pv->source ) {
				pv->source.transform = Translation( ToPhase( v->origin ) );
			}
			PHASEMetaParameter *g = pv->event.metaParameters[ GainIdFor( pv, channels ) ];
			if ( g ) {
				g.value = @( gain < 4 ? gain : 4 );
			}
			PHASEMetaParameter *send = pv->event.metaParameters[ reverbSendId ];
			if ( send ) {
				const float level = env->reverbLevel * PresetGainFor( env->reverbType ) * env->phaseReverb;
				send.value        = @( v->world ? ( level < 1 ? level : 1 ) : 0 );
			}
			PHASEMetaParameter *reflect = pv->event.metaParameters[ reflectionSendId ];
			if ( reflect ) {
				reflect.value = @( v->world ? env->reflections : 0 );
			}
			memcpy( pv->sentOrigin, v->origin, sizeof( pv->sentOrigin ) );
			pv->sentGain  = (float)gain;
			pv->sentState = v->state;

			if ( v->state == SND_VOICE_PAUSED ) {
				if ( pv->started && !pv->paused ) {
					[ pv->event pause ];
					pv->paused   = 1;
					pv->pausedAt = Now();
				}
				continue;
			}
			if ( pv->paused ) {
				[ pv->event resume ];
				pv->paused = 0;
				pv->pausedFor += Now() - pv->pausedAt;
			}
			if ( !pv->started ) {
				Play( pv );
			}
			if ( pv->stream ) {
				const int queued = QueuedFrames( pv );
				if ( queued <= 0 && !pv->streamEnd ) {
					if ( !pv->dry ) {
						atomic_fetch_add( &underruns, 1 );
						pv->dry = 1;
					}
				} else {
					pv->dry = 0;
				}
			}
		}
	}
}

static int PH_VoiceDone( int voice )
{
	phaseVoice_t *pv = &voices[ voice ];
	if ( !pv->event ) {
		return 1;
	}
	if ( !pv->started ) {
		return 0;
	}
	if ( pv->stream ) {
		return pv->streamEnd && QueuedFrames( pv ) <= 0;
	}
	return atomic_load( &pv->done );
}

static double PH_VoiceTime( int voice )
{
	const phaseVoice_t *pv = &voices[ voice ];
	if ( !pv->event || !pv->started ) {
		return 0;
	}
	const double end = pv->paused ? pv->pausedAt : Now();
	return end - pv->startedAt - pv->pausedFor;
}

/* --- streams ------------------------------------------------------------------- */

static NSString *StreamAsset( int rate, int channels )
{
	NSString *key = [ NSString stringWithFormat:@"%d/%d", rate, channels ];
	NSString *have = streamEvents[ key ];
	if ( have ) {
		return have;
	}
	NSError                       *error = nil;
	PHASEPushStreamNodeDefinition *node  = [ [ PHASEPushStreamNodeDefinition alloc ]
        initWithMixerDefinition:channels == 2 ? (PHASEMixerDefinition *)stereoMixer : (PHASEMixerDefinition *)monoMixer
                         format:FloatFormat( rate, channels )
                     identifier:@"stream" ];
	PHASESoundEventNodeAsset *asset = [ engine.assetRegistry
	    registerSoundEventAssetWithRootNode:node
	                             identifier:[ NSString stringWithFormat:@"stream.%d.%d", rate, channels ]
	                                  error:&error ];
	if ( !asset ) {
		Report( error, "stream asset" );
		return nil;
	}
	streamEvents[ key ] = asset.identifier;
	return asset.identifier;
}

static void PH_StreamReset( int voice )
{
	if ( !engine ) {
		return;
	}
	@autoreleasepool {
		StopVoice( &voices[ voice ] );
		voices[ voice ].stream = 1;
	}
}

static void PH_StreamQueue( int voice, const short *samples, int frames, int channels, int rate )
{
	if ( !engine || frames <= 0 ) {
		return;
	}
	@autoreleasepool {
		phaseVoice_t *pv = &voices[ voice ];
		if ( !pv->event || !pv->stream || pv->streamRate != rate || pv->streamChannels != channels ) {
			StopVoice( pv );
			NSString *asset = StreamAsset( rate, channels );
			if ( !asset || !StartEvent( voice, pv, asset, 0 ) ) {
				return;
			}
			pv->stream         = 1;
			pv->streamRate     = rate;
			pv->streamChannels = channels;
		}
		PHASEPushStreamNode *node = pv->event.pushStreamNodes[ @"stream" ];
		if ( !node ) {
			return;
		}
		AVAudioPCMBuffer *buffer = [ [ AVAudioPCMBuffer alloc ] initWithPCMFormat:FloatFormat( rate, channels )
		                                                            frameCapacity:(AVAudioFrameCount)frames ];
		buffer.frameLength = (AVAudioFrameCount)frames;
		for ( int c = 0; c < channels; c++ ) {
			float *out = buffer.floatChannelData[ c ];
			for ( int f = 0; f < frames; f++ ) {
				out[ f ] = samples[ f * channels + c ] / 32768.0f;
			}
		}
		/* frames go in the low half; the queue never nears 2^31 frames */
		const uint64_t serial = atomic_fetch_add( &pv->streamQueue, (uint64_t)frames ) >> 32;
		pv->streamEnd         = 0;
		_Atomic uint64_t *queue = &pv->streamQueue;
		const uint32_t    n     = (uint32_t)frames;
		[ node scheduleBuffer:buffer
		    completionCallbackType:PHASEPushStreamCompletionDataRendered
		         completionHandler:^( PHASEPushStreamCompletionCallbackCondition condition ) {
			         /* PHASE's thread: an atomic, nothing else */
			         uint64_t old = atomic_load( queue );
			         while ( ( old >> 32 ) == serial &&
			                 !atomic_compare_exchange_weak( queue, &old, ( old & 0xffffffff00000000ull ) |
			                                                                 (uint32_t)( (uint32_t)old - n ) ) ) {
			         }
			         (void)condition;
		         } ];
	}
}

static int PH_StreamQueued( int voice )
{
	const int q = QueuedFrames( &voices[ voice ] );
	return q > 0 ? q : 0;
}

static void PH_StreamEnd( int voice )
{
	voices[ voice ].streamEnd = 1;
}

static void PH_Stats( sndBackendStats_t *out )
{
	out->sources = 0;
	for ( int i = 0; i < SND_MAX_VOICES; i++ ) {
		out->sources += voices[ i ].event ? 1 : 0;
	}
	out->buffers         = buffersAlive;
	out->streamUnderruns = atomic_load( &underruns );
	out->hrtf            = engine && engine.outputSpatializationMode == PHASESpatializationModeAlwaysUseBinaural;
	out->headTracking    = 0;
	if ( @available( macOS 15.0, * ) ) {
		out->headTracking = listener && listener.automaticHeadTrackingFlags != 0;
	}
}

static int PH_ReadBack( int voice, float origin[ 3 ], float *gain, int *state )
{
	const phaseVoice_t *pv = &voices[ voice ];
	if ( !pv->event ) {
		return 0;
	}
	@autoreleasepool {
		/* from PHASE's own objects, not from what was meant */
		if ( pv->source ) {
			const simd_float4 p = pv->source.transform.columns[ 3 ];
			origin[ 0 ]         = -p.z * UNITS_PER_METER;
			origin[ 1 ]         = -p.x * UNITS_PER_METER;
			origin[ 2 ]         = p.y * UNITS_PER_METER;
		} else {
			memcpy( origin, pv->sentOrigin, sizeof( pv->sentOrigin ) );
		}
		const int channels = pv->stream ? pv->streamChannels : ( pv->buffer >= 0 ? buffers[ pv->buffer ].channels : 1 );
		PHASEMetaParameter *g = pv->event.metaParameters[ GainIdFor( pv, channels ) ];
		*gain  = g ? [ g.value floatValue ] : -1;
		*state = pv->paused ? SND_VOICE_PAUSED : pv->started ? SND_VOICE_PLAYING : SND_VOICE_FREE;
	}
	return 1;
}

const sndBackend_t snd_phase = {
	"phase",         PH_Open,        PH_Close,        PH_DeviceName,  PH_Connected,  PH_Reopen,
	PH_ListDevices,  PH_BufferCreate, PH_BufferFree,  PH_Update,      PH_VoiceDone,  PH_VoiceTime,
	PH_StreamQueue,  PH_StreamQueued, PH_StreamReset, PH_StreamEnd,   NULL,          PH_Stats,
	PH_ReadBack,     PH_LoadGeometry, PH_PlaceSubmodels, PH_OcclusionReadBack,
};
