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
 * Not carried over from OpenAL Soft: the underwater low-pass (PHASE has no
 * per-source filter), loopback rendering (PHASE renders only to a device),
 * and named output devices (PHASE follows the system output). A sound0.txt
 * loop block plays its loop segment from the start, without its lead-in.
 * docs/DEVIATIONS.md lists these.
 */
#import <AVFAudio/AVFAudio.h>
#import <Foundation/Foundation.h>
#import <PHASE/PHASE.h>

#include <stdatomic.h>
#include <string.h>

#include "snd_backend.h"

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
	atomic_int       queuedFrames;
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
static NSString                    *spatialGainId, *monoGainId, *stereoGainId, *reverbSendId;
static phaseVoice_t                 voices[ SND_MAX_VOICES ];
static phaseBuffer_t               *buffers;
static int                          bufferCount;
static int                          buffersAlive;
static atomic_int                   underruns;
static int                          reverbType = -1;
static NSMutableDictionary<NSString *, NSString *> *streamEvents; /* "rate/channels" -> asset */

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

		/* the spatial mixer: direct path and late reverb, no distance model */
		PHASESpatialPipeline *pipeline = [ [ PHASESpatialPipeline alloc ]
		    initWithFlags:PHASESpatialPipelineFlagDirectPathTransmission | PHASESpatialPipelineFlagLateReverb ];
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
		Com_Printf( "PHASE: started (%s)\n", p->hrtf > 0 ? "binaural" : p->hrtf == 0 ? "channel based" : "automatic" );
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
	atomic_store( &v->done, 0 );
	atomic_store( &v->queuedFrames, 0 );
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

static void Play( phaseVoice_t *pv )
{
	phaseVoice_t *target = pv;
	atomic_store( &target->done, 0 );
	[ pv->event startWithCompletion:^( PHASESoundEventStartHandlerReason reason ) {
		/* PHASE's thread: an atomic, nothing else */
		atomic_store( &target->done, 1 );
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
					const int      spatial = !v->relative && b->channels == 1;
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
				send.value = @( v->world ? env->reverbLevel : 0 );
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
				const int queued = atomic_load( &pv->queuedFrames );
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
		return pv->streamEnd && atomic_load( &pv->queuedFrames ) <= 0;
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
		atomic_fetch_add( &pv->queuedFrames, frames );
		pv->streamEnd     = 0;
		atomic_int *count = &pv->queuedFrames;
		const int   n     = frames;
		[ node scheduleBuffer:buffer
		    completionCallbackType:PHASEPushStreamCompletionDataRendered
		         completionHandler:^( PHASEPushStreamCompletionCallbackCondition condition ) {
			         /* PHASE's thread: an atomic, nothing else */
			         atomic_fetch_sub( count, n );
			         (void)condition;
		         } ];
	}
}

static int PH_StreamQueued( int voice )
{
	const int q = atomic_load( &voices[ voice ].queuedFrames );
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
	PH_ReadBack,
};
