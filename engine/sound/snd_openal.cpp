// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - the OpenAL Soft back end (chunks 7.1, 7.4, 7.5, 7.6, 7.8).
//
// OpenAL Soft is loaded when sound starts, not linked: the build needs only
// its headers (vendor/openal-soft, public domain), and the library (LGPL)
// stays a separate file the player can replace. It plays through Core Audio,
// WASAPI or PipeWire/PulseAudio, whichever the system has. The search order
// is $FAKK2_OPENAL_LIBRARY, then the copy bundled beside the program, then
// the system's. Apple's own OpenAL.framework is not OpenAL Soft (no loopback,
// no EFX) and is never used.
//
// What it does with the core's state (snd_backend.h):
//  - a source per voice, made when the voice is first used;
//  - the distance model is AL_INVERSE_DISTANCE_CLAMPED with the reference
//    distance at the sound's minimum distance and rolloff 1, which is the
//    curve Ritual documented (halved per doubling past minDist);
//  - the reverb is an EAX reverb effect loaded with the EFX preset of the
//    same EAX 2 environment (efx-presets.h names all 26), its slot gain the
//    game's reverb level; the underwater filter is a low-pass on the direct
//    path of sounds in the world;
//  - output devices: s_device, or the system default followed when it
//    changes (ALC_SOFT_reopen_device keeps every source and buffer);
//  - HRTF (ALC_SOFT_HRTF) on, off or the device's choice (chunk 7.8);
//  - loopback (ALC_SOFT_loopback): float samples rendered on request, with
//    the output limiter off, for the tests.
#include "snd_backend.h"

#include "../qcommon/q_shared.h"
#include "../qcommon/qcommon.h"

#define AL_ALEXT_PROTOTYPES_NOT_WANTED
#include "AL/al.h"
#include "AL/alc.h"
#include "AL/alext.h"
#include "AL/efx-presets.h"
#include "AL/efx.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

#include "../sys/sys_loadlib.h"

extern "C" const char *const *Sys_OpenALLibraryNames( void ); // engine/sys/sys_openal.c

namespace {

// --- the library ---------------------------------------------------------------

void *library = nullptr;

#define AL_FUNCS( X )                                                                                                   \
	X( LPALCOPENDEVICE, alcOpenDevice )                                                                                \
	X( LPALCCLOSEDEVICE, alcCloseDevice )                                                                              \
	X( LPALCCREATECONTEXT, alcCreateContext )                                                                          \
	X( LPALCDESTROYCONTEXT, alcDestroyContext )                                                                        \
	X( LPALCMAKECONTEXTCURRENT, alcMakeContextCurrent )                                                                \
	X( LPALCGETSTRING, alcGetString )                                                                                  \
	X( LPALCGETINTEGERV, alcGetIntegerv )                                                                              \
	X( LPALCISEXTENSIONPRESENT, alcIsExtensionPresent )                                                                \
	X( LPALCGETPROCADDRESS, alcGetProcAddress )                                                                        \
	X( LPALCGETERROR, alcGetError )                                                                                    \
	X( LPALGETPROCADDRESS, alGetProcAddress )                                                                          \
	X( LPALGETERROR, alGetError )                                                                                      \
	X( LPALISEXTENSIONPRESENT, alIsExtensionPresent )                                                                  \
	X( LPALGETSTRING, alGetString )                                                                                    \
	X( LPALGENSOURCES, alGenSources )                                                                                  \
	X( LPALDELETESOURCES, alDeleteSources )                                                                            \
	X( LPALSOURCEI, alSourcei )                                                                                        \
	X( LPALSOURCE3I, alSource3i )                                                                                      \
	X( LPALSOURCEF, alSourcef )                                                                                        \
	X( LPALSOURCE3F, alSource3f )                                                                                      \
	X( LPALSOURCEPLAY, alSourcePlay )                                                                                  \
	X( LPALSOURCEPAUSE, alSourcePause )                                                                                \
	X( LPALSOURCESTOP, alSourceStop )                                                                                  \
	X( LPALSOURCEREWIND, alSourceRewind )                                                                              \
	X( LPALGETSOURCEI, alGetSourcei )                                                                                  \
	X( LPALGETSOURCEF, alGetSourcef )                                                                                  \
	X( LPALSOURCEQUEUEBUFFERS, alSourceQueueBuffers )                                                                  \
	X( LPALSOURCEUNQUEUEBUFFERS, alSourceUnqueueBuffers )                                                              \
	X( LPALGENBUFFERS, alGenBuffers )                                                                                  \
	X( LPALDELETEBUFFERS, alDeleteBuffers )                                                                            \
	X( LPALBUFFERDATA, alBufferData )                                                                                  \
	X( LPALBUFFERIV, alBufferiv )                                                                                      \
	X( LPALLISTENERF, alListenerf )                                                                                    \
	X( LPALLISTENER3F, alListener3f )                                                                                  \
	X( LPALLISTENERFV, alListenerfv )                                                                                  \
	X( LPALDISTANCEMODEL, alDistanceModel )                                                                            \
	X( LPALDOPPLERFACTOR, alDopplerFactor )

#define DECLARE( type, name ) type q##name = nullptr;
AL_FUNCS( DECLARE )
#undef DECLARE

// extensions, from alcGetProcAddress / alGetProcAddress
LPALCLOOPBACKOPENDEVICESOFT       qalcLoopbackOpenDeviceSOFT       = nullptr;
LPALCISRENDERFORMATSUPPORTEDSOFT  qalcIsRenderFormatSupportedSOFT  = nullptr;
LPALCRENDERSAMPLESSOFT            qalcRenderSamplesSOFT            = nullptr;
LPALCREOPENDEVICESOFT             qalcReopenDeviceSOFT             = nullptr;
LPALGENEFFECTS                    qalGenEffects                    = nullptr;
LPALDELETEEFFECTS                 qalDeleteEffects                 = nullptr;
LPALEFFECTI                       qalEffecti                       = nullptr;
LPALEFFECTF                       qalEffectf                       = nullptr;
LPALEFFECTFV                      qalEffectfv                      = nullptr;
LPALGENAUXILIARYEFFECTSLOTS       qalGenAuxiliaryEffectSlots       = nullptr;
LPALDELETEAUXILIARYEFFECTSLOTS    qalDeleteAuxiliaryEffectSlots    = nullptr;
LPALAUXILIARYEFFECTSLOTI          qalAuxiliaryEffectSloti          = nullptr;
LPALAUXILIARYEFFECTSLOTF          qalAuxiliaryEffectSlotf          = nullptr;
LPALGENFILTERS                    qalGenFilters                    = nullptr;
LPALDELETEFILTERS                 qalDeleteFilters                 = nullptr;
LPALFILTERI                       qalFilteri                       = nullptr;
LPALFILTERF                       qalFilterf                       = nullptr;

void *OpenLibrary( const char *path )
{
	return Sys_LoadLibrary( path );
}

void *LibrarySymbol( const char *name )
{
	return Sys_LoadFunction( library, name );
}

void CloseLibrary()
{
	if ( library ) {
		Sys_UnloadLibrary( library );
	}
	library = nullptr;
}

bool LoadLibraryOnce()
{
	if ( library ) {
		return true;
	}
	std::vector<std::string> candidates;
	if ( const char *env = getenv( "FAKK2_OPENAL_LIBRARY" ) ) {
		candidates.emplace_back( env );
	}
	for ( const char *const *name = Sys_OpenALLibraryNames(); *name; name++ ) {
		candidates.emplace_back( *name );
	}
	for ( const std::string &path : candidates ) {
		library = OpenLibrary( path.c_str() );
		if ( !library ) {
			continue;
		}
		bool ok = true;
#define LOAD( type, name )                                                                                              \
	q##name = reinterpret_cast<type>( LibrarySymbol( #name ) );                                                         \
	ok      = ok && q##name != nullptr;
		AL_FUNCS( LOAD )
#undef LOAD
		// OpenAL Soft names itself; anything else (an old system OpenAL) lacks
		// what the game needs
		if ( ok && qalcIsExtensionPresent( nullptr, "ALC_SOFT_loopback" ) ) {
			Com_Printf( "OpenAL Soft: %s\n", path.c_str() );
			return true;
		}
		CloseLibrary();
	}
	Com_Printf( S_COLOR_YELLOW "Sound: OpenAL Soft not found (install it, or set FAKK2_OPENAL_LIBRARY)\n" );
	return false;
}

// --- state -----------------------------------------------------------------------

struct StreamBuffer {
	ALuint buffer;
	int    frames;
};

struct Source {
	ALuint id         = 0;
	bool   made       = false;
	int    generation = -1;
	bool   started    = false; // played since its sound began
	bool   stream     = false;
	bool   streamEnd  = false;
	int    buffer     = -1;
	int    paused     = 0;
	std::deque<StreamBuffer> queued;
	int    queuedFrames = 0;
	ALuint slot       = 0;   // what was last set, to avoid resending
	ALuint filter     = 0;
};

ALCdevice  *device   = nullptr;
ALCcontext *context  = nullptr;
bool        loopback = false;
bool        efx      = false;
bool        followDefault = false;
std::string deviceName;
std::string defaultAtOpen;
std::vector<ALint> attributes;

std::vector<Source> sources;
std::vector<ALuint> buffers;     // index: back-end buffer number; 0 = free
std::vector<ALuint> spareStream; // stream buffers to reuse
int                 buffersAlive = 0;
int                 underruns    = 0;

ALuint effect      = 0;
ALuint effectSlot  = 0;
ALuint lowpass     = 0;
int    reverbType  = -1;
float  reverbLevel = -1;

// the EAX 2 environments, in the game's order (eax_mode_t)
const EFXEAXREVERBPROPERTIES kPresets[ 26 ] = {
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

// game (x forward, y left, z up) to OpenAL (x right, y up, z back)
void ToAL( const float *in, float *out )
{
	out[ 0 ] = -in[ 1 ];
	out[ 1 ] = in[ 2 ];
	out[ 2 ] = -in[ 0 ];
}

template <typename F>
void LoadProc( F &fn, const char *name, bool alc )
{
	fn = reinterpret_cast<F>( alc ? qalcGetProcAddress( device, name ) : qalGetProcAddress( name ) );
}

void LoadEfx()
{
	efx = false;
	if ( !qalcIsExtensionPresent( device, "ALC_EXT_EFX" ) ) {
		return;
	}
	LoadProc( qalGenEffects, "alGenEffects", false );
	LoadProc( qalDeleteEffects, "alDeleteEffects", false );
	LoadProc( qalEffecti, "alEffecti", false );
	LoadProc( qalEffectf, "alEffectf", false );
	LoadProc( qalEffectfv, "alEffectfv", false );
	LoadProc( qalGenAuxiliaryEffectSlots, "alGenAuxiliaryEffectSlots", false );
	LoadProc( qalDeleteAuxiliaryEffectSlots, "alDeleteAuxiliaryEffectSlots", false );
	LoadProc( qalAuxiliaryEffectSloti, "alAuxiliaryEffectSloti", false );
	LoadProc( qalAuxiliaryEffectSlotf, "alAuxiliaryEffectSlotf", false );
	LoadProc( qalGenFilters, "alGenFilters", false );
	LoadProc( qalDeleteFilters, "alDeleteFilters", false );
	LoadProc( qalFilteri, "alFilteri", false );
	LoadProc( qalFilterf, "alFilterf", false );
	if ( !qalGenEffects || !qalGenAuxiliaryEffectSlots || !qalGenFilters || !qalEffecti || !qalEffectf
	     || !qalEffectfv || !qalAuxiliaryEffectSloti || !qalAuxiliaryEffectSlotf || !qalFilteri || !qalFilterf ) {
		return;
	}
	qalGenEffects( 1, &effect );
	qalEffecti( effect, AL_EFFECT_TYPE, AL_EFFECT_EAXREVERB );
	qalGenAuxiliaryEffectSlots( 1, &effectSlot );
	qalGenFilters( 1, &lowpass );
	qalFilteri( lowpass, AL_FILTER_TYPE, AL_FILTER_LOWPASS );
	qalFilterf( lowpass, AL_LOWPASS_GAIN, 0.8f );
	qalFilterf( lowpass, AL_LOWPASS_GAINHF, 0.15f );
	efx        = qalGetError() == AL_NO_ERROR;
	reverbType = -1;
}

void SetReverb( int type, float level )
{
	if ( !efx || ( type == reverbType && level == reverbLevel ) ) {
		return;
	}
	if ( type != reverbType ) {
		const EFXEAXREVERBPROPERTIES &r = kPresets[ std::clamp( type, 0, 25 ) ];
		qalEffectf( effect, AL_EAXREVERB_DENSITY, r.flDensity );
		qalEffectf( effect, AL_EAXREVERB_DIFFUSION, r.flDiffusion );
		qalEffectf( effect, AL_EAXREVERB_GAIN, r.flGain );
		qalEffectf( effect, AL_EAXREVERB_GAINHF, r.flGainHF );
		qalEffectf( effect, AL_EAXREVERB_GAINLF, r.flGainLF );
		qalEffectf( effect, AL_EAXREVERB_DECAY_TIME, r.flDecayTime );
		qalEffectf( effect, AL_EAXREVERB_DECAY_HFRATIO, r.flDecayHFRatio );
		qalEffectf( effect, AL_EAXREVERB_DECAY_LFRATIO, r.flDecayLFRatio );
		qalEffectf( effect, AL_EAXREVERB_REFLECTIONS_GAIN, r.flReflectionsGain );
		qalEffectf( effect, AL_EAXREVERB_REFLECTIONS_DELAY, r.flReflectionsDelay );
		qalEffectfv( effect, AL_EAXREVERB_REFLECTIONS_PAN, r.flReflectionsPan );
		qalEffectf( effect, AL_EAXREVERB_LATE_REVERB_GAIN, r.flLateReverbGain );
		qalEffectf( effect, AL_EAXREVERB_LATE_REVERB_DELAY, r.flLateReverbDelay );
		qalEffectfv( effect, AL_EAXREVERB_LATE_REVERB_PAN, r.flLateReverbPan );
		qalEffectf( effect, AL_EAXREVERB_ECHO_TIME, r.flEchoTime );
		qalEffectf( effect, AL_EAXREVERB_ECHO_DEPTH, r.flEchoDepth );
		qalEffectf( effect, AL_EAXREVERB_MODULATION_TIME, r.flModulationTime );
		qalEffectf( effect, AL_EAXREVERB_MODULATION_DEPTH, r.flModulationDepth );
		qalEffectf( effect, AL_EAXREVERB_AIR_ABSORPTION_GAINHF, r.flAirAbsorptionGainHF );
		qalEffectf( effect, AL_EAXREVERB_HFREFERENCE, r.flHFReference );
		qalEffectf( effect, AL_EAXREVERB_LFREFERENCE, r.flLFReference );
		qalEffectf( effect, AL_EAXREVERB_ROOM_ROLLOFF_FACTOR, r.flRoomRolloffFactor );
		qalEffecti( effect, AL_EAXREVERB_DECAY_HFLIMIT, r.iDecayHFLimit );
		qalAuxiliaryEffectSloti( effectSlot, AL_EFFECTSLOT_EFFECT, ALint( effect ) );
	}
	qalAuxiliaryEffectSlotf( effectSlot, AL_EFFECTSLOT_GAIN, level );
	reverbType  = type;
	reverbLevel = level;
}

void BuildAttributes( const sndOpenParams_t *p )
{
	attributes.clear();
	if ( p->rate > 0 ) {
		attributes.insert( attributes.end(), {ALC_FREQUENCY, p->rate} );
	}
	attributes.insert( attributes.end(), {ALC_MONO_SOURCES, (std::max)( 32, p->maxVoices + 8 ), ALC_STEREO_SOURCES, 8} );
	// ALC_SOFT_HRTF is a device extension, so it cannot be asked about before
	// a device is open; OpenAL Soft (the only library this loads) has it
	attributes.insert( attributes.end(),
	                   {ALC_HRTF_SOFT, p->loopback ? ALC_FALSE : p->hrtf < 0 ? ALC_DONT_CARE_SOFT : p->hrtf ? ALC_TRUE : ALC_FALSE} );
	if ( p->loopback ) {
		attributes.insert( attributes.end(), {ALC_FORMAT_CHANNELS_SOFT, p->channels == 2 ? ALC_STEREO_SOFT : ALC_MONO_SOFT,
		                                      ALC_FORMAT_TYPE_SOFT, ALC_FLOAT_SOFT, ALC_OUTPUT_LIMITER_SOFT, ALC_FALSE} );
	}
	attributes.push_back( 0 );
}

std::string CurrentDeviceName()
{
	const ALCchar *name = qalcGetString( device, ALC_ALL_DEVICES_SPECIFIER );
	if ( !name || !name[ 0 ] ) {
		name = qalcGetString( device, ALC_DEVICE_SPECIFIER );
	}
	return name ? name : "";
}

std::string DefaultDeviceName()
{
	const ALCchar *name = qalcGetString( nullptr, ALC_DEFAULT_ALL_DEVICES_SPECIFIER );
	return name ? name : "";
}

Source &SourceFor( int voice )
{
	if ( voice >= int( sources.size() ) ) {
		sources.resize( size_t( voice ) + 1 );
	}
	Source &s = sources[ size_t( voice ) ];
	if ( !s.made ) {
		qalGenSources( 1, &s.id );
		s.made = qalGetError() == AL_NO_ERROR;
		if ( s.made ) {
			qalSourcef( s.id, AL_MAX_DISTANCE, 1.0e9f );
			qalSourcef( s.id, AL_MAX_GAIN, 4.0f ); // a boosted sound (BUG-008) goes above 1, as under PHASE
		}
	}
	return s;
}

// A stopped source counts every queued buffer as played; rewinding it to
// AL_INITIAL makes what is queued next count as waiting again.
void DropStreamBuffers( Source &s )
{
	qalSourceStop( s.id );
	qalSourcei( s.id, AL_BUFFER, 0 ); // unqueues everything
	qalSourceRewind( s.id );
	for ( const StreamBuffer &b : s.queued ) {
		spareStream.push_back( b.buffer );
	}
	s.queued.clear();
	s.queuedFrames = 0;
}

void RecycleProcessed( Source &s )
{
	ALint processed = 0;
	qalGetSourcei( s.id, AL_BUFFERS_PROCESSED, &processed );
	while ( processed-- > 0 && !s.queued.empty() ) {
		ALuint id = 0;
		qalSourceUnqueueBuffers( s.id, 1, &id );
		s.queuedFrames -= s.queued.front().frames;
		s.queued.pop_front();
		spareStream.push_back( id );
	}
}

ALint SourceState( const Source &s )
{
	ALint state = AL_INITIAL;
	qalGetSourcei( s.id, AL_SOURCE_STATE, &state );
	return state;
}

// --- the back end ---------------------------------------------------------------------

int Open( const sndOpenParams_t *p )
{
	if ( !LoadLibraryOnce() ) {
		return 0;
	}
	loopback = p->loopback != 0;
	BuildAttributes( p );
	if ( loopback ) {
		qalcLoopbackOpenDeviceSOFT      = reinterpret_cast<LPALCLOOPBACKOPENDEVICESOFT>( qalcGetProcAddress( nullptr, "alcLoopbackOpenDeviceSOFT" ) );
		qalcIsRenderFormatSupportedSOFT = reinterpret_cast<LPALCISRENDERFORMATSUPPORTEDSOFT>( qalcGetProcAddress( nullptr, "alcIsRenderFormatSupportedSOFT" ) );
		qalcRenderSamplesSOFT           = reinterpret_cast<LPALCRENDERSAMPLESSOFT>( qalcGetProcAddress( nullptr, "alcRenderSamplesSOFT" ) );
		if ( !qalcLoopbackOpenDeviceSOFT || !qalcRenderSamplesSOFT ) {
			return 0;
		}
		device = qalcLoopbackOpenDeviceSOFT( nullptr );
	} else {
		followDefault = !p->device || !p->device[ 0 ];
		device        = qalcOpenDevice( followDefault ? nullptr : p->device );
		if ( !device && !followDefault ) {
			Com_Printf( "Sound: no device '%s'; using the default\n", p->device );
			followDefault = true;
			device        = qalcOpenDevice( nullptr );
		}
	}
	if ( !device ) {
		Com_Printf( S_COLOR_YELLOW "Sound: OpenAL Soft could not open a device\n" );
		return 0;
	}
	context = qalcCreateContext( device, attributes.data() );
	if ( !context || !qalcMakeContextCurrent( context ) ) {
		Com_Printf( S_COLOR_YELLOW "Sound: OpenAL Soft could not make a context\n" );
		if ( context ) {
			qalcDestroyContext( context );
		}
		qalcCloseDevice( device );
		device = nullptr;
		context = nullptr;
		return 0;
	}
	qalcReopenDeviceSOFT = reinterpret_cast<LPALCREOPENDEVICESOFT>( qalcGetProcAddress( device, "alcReopenDeviceSOFT" ) );
	qalDistanceModel( AL_INVERSE_DISTANCE_CLAMPED );
	qalDopplerFactor( 0.0f );
	LoadEfx();
	deviceName    = loopback ? "loopback" : CurrentDeviceName();
	defaultAtOpen = loopback ? "" : DefaultDeviceName();
	buffers.assign( 1, 0 );
	buffersAlive = 0;
	underruns    = 0;
	if ( !loopback ) {
		// Open-F.A.K.K.2: what OpenAL Soft started with, always printed
		// (console and log), whatever com_verbose says.
		ALCint hrtf = 0, frequency = 0, mono = 0, stereo = 0;
		qalcGetIntegerv( device, ALC_HRTF_SOFT, 1, &hrtf );
		qalcGetIntegerv( device, ALC_FREQUENCY, 1, &frequency );
		qalcGetIntegerv( device, ALC_MONO_SOURCES, 1, &mono );
		qalcGetIntegerv( device, ALC_STEREO_SOURCES, 1, &stereo );
		const char *version  = qalGetString( AL_VERSION );
		const char *renderer = qalGetString( AL_RENDERER );
		Com_Printf( "----- [OpenAL Soft] initialized -----\n" );
		Com_Printf( "[OpenAL Soft] version: %s (%s)\n", version ? version : "?", renderer ? renderer : "?" );
		Com_Printf( "[OpenAL Soft] device: %s%s\n", deviceName.c_str(), followDefault ? " (system default)" : "" );
		Com_Printf( "[OpenAL Soft] output: %d Hz, %d mono / %d stereo sources\n", frequency, mono, stereo );
		Com_Printf( "[OpenAL Soft] HRTF: %s, EFX reverb: %s\n", hrtf ? "on" : "off", efx ? "on" : "off" );
		Com_Printf( "-------------------------------------\n" );
	}
	return 1;
}

void Close()
{
	if ( !device ) {
		return;
	}
	for ( Source &s : sources ) {
		if ( s.made ) {
			qalSourceStop( s.id );
			qalSourcei( s.id, AL_BUFFER, 0 );
			qalDeleteSources( 1, &s.id );
		}
	}
	sources.clear();
	for ( size_t i = 1; i < buffers.size(); i++ ) {
		if ( buffers[ i ] ) {
			qalDeleteBuffers( 1, &buffers[ i ] );
		}
	}
	buffers.clear();
	if ( !spareStream.empty() ) {
		qalDeleteBuffers( ALsizei( spareStream.size() ), spareStream.data() );
	}
	spareStream.clear();
	if ( efx ) {
		qalDeleteAuxiliaryEffectSlots( 1, &effectSlot );
		qalDeleteEffects( 1, &effect );
		qalDeleteFilters( 1, &lowpass );
	}
	efx = false;
	qalcMakeContextCurrent( nullptr );
	qalcDestroyContext( context );
	qalcCloseDevice( device );
	context      = nullptr;
	device       = nullptr;
	buffersAlive = 0;
}

const char *DeviceName()
{
	return deviceName.c_str();
}

int Connected()
{
	if ( !device || loopback ) {
		return 1;
	}
	ALCint connected = 1;
	if ( qalcIsExtensionPresent( device, "ALC_EXT_disconnect" ) ) {
		qalcGetIntegerv( device, ALC_CONNECTED, 1, &connected );
	}
	if ( !connected ) {
		return 0;
	}
	// following the system default: has it moved?
	if ( followDefault ) {
		const std::string now = DefaultDeviceName();
		if ( !now.empty() && now != defaultAtOpen ) {
			return 0;
		}
	}
	return 1;
}

int Reopen( const char *name )
{
	if ( !device || loopback || !qalcReopenDeviceSOFT ) {
		return 0;
	}
	const bool toDefault = !name || !name[ 0 ];
	if ( !qalcReopenDeviceSOFT( device, toDefault ? nullptr : name, attributes.data() ) ) {
		return 0;
	}
	followDefault = toDefault;
	deviceName    = CurrentDeviceName();
	defaultAtOpen = DefaultDeviceName();
	return 1;
}

void ListDevices( void ( *each )( const char * ) )
{
	if ( !library ) {
		return;
	}
	const ALCchar *list = qalcGetString( nullptr, ALC_ALL_DEVICES_SPECIFIER );
	for ( const ALCchar *p = list; p && *p; p += strlen( p ) + 1 ) {
		each( p );
	}
}

int BufferCreate( const short *samples, int frames, int channels, int rate, int loopStart, int loopEnd )
{
	if ( !device || frames <= 0 ) {
		return -1;
	}
	ALuint id = 0;
	qalGenBuffers( 1, &id );
	qalBufferData( id, channels == 2 ? AL_FORMAT_STEREO16 : AL_FORMAT_MONO16, samples,
	               ALsizei( size_t( frames ) * size_t( channels ) * sizeof( short ) ), rate );
	if ( loopStart >= 0 || loopEnd >= 0 ) {
		const ALint points[ 2 ] = {(std::max)( 0, loopStart ), loopEnd > 0 ? loopEnd : frames};
		if ( points[ 0 ] < points[ 1 ] ) {
			qalBufferiv( id, AL_LOOP_POINTS_SOFT, points );
		}
	}
	if ( qalGetError() != AL_NO_ERROR ) {
		qalDeleteBuffers( 1, &id );
		return -1;
	}
	size_t slot = 1;
	while ( slot < buffers.size() && buffers[ slot ] ) {
		slot++;
	}
	if ( slot == buffers.size() ) {
		buffers.push_back( 0 );
	}
	buffers[ slot ] = id;
	buffersAlive++;
	return int( slot ) - 1;
}

void BufferFree( int buffer )
{
	const size_t slot = size_t( buffer ) + 1;
	if ( buffer < 0 || slot >= buffers.size() || !buffers[ slot ] ) {
		return;
	}
	// detach it from any source still holding it
	for ( Source &s : sources ) {
		if ( s.made && !s.stream && s.buffer == buffer ) {
			qalSourceStop( s.id );
			qalSourcei( s.id, AL_BUFFER, 0 );
			s.buffer = -1;
		}
	}
	qalDeleteBuffers( 1, &buffers[ slot ] );
	buffers[ slot ] = 0;
	buffersAlive--;
}

void Update( const sndVoice_t *voices, int count, const sndListener_t *l, const sndEnvironment_t *env )
{
	if ( !device ) {
		return;
	}
	float at[ 6 ];
	float pos[ 3 ];
	ToAL( l->origin, pos );
	ToAL( l->forward, at );
	ToAL( l->up, at + 3 );
	qalListener3f( AL_POSITION, pos[ 0 ], pos[ 1 ], pos[ 2 ] );
	qalListenerfv( AL_ORIENTATION, at );
	qalListenerf( AL_GAIN, l->gain );
	SetReverb( env->reverbType, env->reverbLevel );

	for ( int i = 0; i < count; i++ ) {
		const sndVoice_t &v = voices[ i ];
		if ( v.state == SND_VOICE_FREE ) {
			if ( i < int( sources.size() ) && sources[ size_t( i ) ].made ) {
				Source &s = sources[ size_t( i ) ];
				if ( s.generation != -1 ) {
					if ( s.stream ) {
						DropStreamBuffers( s );
					} else {
						qalSourceStop( s.id );
						qalSourcei( s.id, AL_BUFFER, 0 );
					}
					s.generation = -1;
					s.buffer     = -1;
					s.stream     = false;
					s.started    = false;
				}
			}
			continue;
		}
		Source &s = SourceFor( i );
		if ( !s.made ) {
			continue;
		}
		if ( s.generation != v.generation ) {
			if ( v.buffer >= 0 ) {
				if ( s.stream ) {
					DropStreamBuffers( s );
				}
				qalSourceStop( s.id );
				const size_t slot = size_t( v.buffer ) + 1;
				qalSourcei( s.id, AL_BUFFER, slot < buffers.size() ? ALint( buffers[ slot ] ) : 0 );
				s.stream = false;
			} else if ( !s.stream ) {
				DropStreamBuffers( s );
				s.stream = true;
			}
			s.generation = v.generation;
			s.buffer     = v.buffer;
			s.started    = false;
			s.paused     = 0;
		}
		qalSourcei( s.id, AL_LOOPING, v.buffer >= 0 && v.looping ? AL_TRUE : AL_FALSE );
		qalSourcei( s.id, AL_SOURCE_RELATIVE, v.relative ? AL_TRUE : AL_FALSE );
		if ( v.relative ) {
			qalSource3f( s.id, AL_POSITION, 0, 0, 0 );
			qalSource3f( s.id, AL_VELOCITY, 0, 0, 0 );
			qalSourcef( s.id, AL_ROLLOFF_FACTOR, 0 );
		} else {
			float p[ 3 ], vel[ 3 ];
			ToAL( v.origin, p );
			ToAL( v.velocity, vel );
			qalSource3f( s.id, AL_POSITION, p[ 0 ], p[ 1 ], p[ 2 ] );
			qalSource3f( s.id, AL_VELOCITY, vel[ 0 ], vel[ 1 ], vel[ 2 ] );
			qalSourcef( s.id, AL_ROLLOFF_FACTOR, 1 );
			qalSourcef( s.id, AL_REFERENCE_DISTANCE, v.minDist > 0 ? v.minDist : 1 );
		}
		qalSourcef( s.id, AL_GAIN, (std::max)( 0.0f, v.gain ) );
		qalSourcef( s.id, AL_PITCH, v.pitch > 0 ? v.pitch : 1 );
		if ( efx ) {
			const ALuint slot   = v.world && env->reverbLevel > 0 ? effectSlot : AL_EFFECTSLOT_NULL;
			const ALuint filter = v.world && env->underwater ? lowpass : AL_FILTER_NULL;
			if ( slot != s.slot ) {
				qalSource3i( s.id, AL_AUXILIARY_SEND_FILTER, ALint( slot ), 0, AL_FILTER_NULL );
				s.slot = slot;
			}
			if ( filter != s.filter ) {
				qalSourcei( s.id, AL_DIRECT_FILTER, ALint( filter ) );
				s.filter = filter;
			}
		}

		const ALint state = SourceState( s );
		if ( v.state == SND_VOICE_PAUSED ) {
			if ( state == AL_PLAYING ) {
				qalSourcePause( s.id );
			}
			continue;
		}
		if ( s.stream ) {
			RecycleProcessed( s );
			if ( state != AL_PLAYING && !s.queued.empty() ) {
				if ( s.started && state == AL_STOPPED && !s.streamEnd ) {
					underruns++; // ran dry before its end
				}
				if ( state != AL_STOPPED || !s.streamEnd ) {
					qalSourcePlay( s.id );
					s.started = true;
				}
			}
		} else if ( !s.started || state == AL_PAUSED ) {
			qalSourcePlay( s.id );
			s.started = true;
		}
	}
}

int VoiceDone( int voice )
{
	if ( voice >= int( sources.size() ) || !sources[ size_t( voice ) ].made ) {
		return 1;
	}
	Source &s = sources[ size_t( voice ) ];
	if ( !s.started ) {
		return 0;
	}
	if ( s.stream ) {
		RecycleProcessed( s );
		return s.streamEnd && s.queued.empty() ? 1 : 0;
	}
	return SourceState( s ) == AL_STOPPED ? 1 : 0;
}

double VoiceTime( int voice )
{
	if ( voice >= int( sources.size() ) || !sources[ size_t( voice ) ].made ) {
		return 0;
	}
	ALfloat seconds = 0;
	qalGetSourcef( sources[ size_t( voice ) ].id, AL_SEC_OFFSET, &seconds );
	return seconds;
}

void StreamQueue( int voice, const short *samples, int frames, int channels, int rate )
{
	Source &s = SourceFor( voice );
	if ( !s.made || frames <= 0 ) {
		return;
	}
	if ( !s.stream ) {
		DropStreamBuffers( s );
		s.stream = true;
	}
	RecycleProcessed( s );
	ALuint id = 0;
	if ( !spareStream.empty() ) {
		id = spareStream.back();
		spareStream.pop_back();
	} else {
		qalGenBuffers( 1, &id );
	}
	qalBufferData( id, channels == 2 ? AL_FORMAT_STEREO16 : AL_FORMAT_MONO16, samples,
	               ALsizei( size_t( frames ) * size_t( channels ) * sizeof( short ) ), rate );
	qalSourceQueueBuffers( s.id, 1, &id );
	s.queued.push_back( {id, frames} );
	s.queuedFrames += frames;
	s.streamEnd = false;
}

int StreamQueued( int voice )
{
	if ( voice >= int( sources.size() ) || !sources[ size_t( voice ) ].made ) {
		return 0;
	}
	Source &s = sources[ size_t( voice ) ];
	RecycleProcessed( s );
	ALint offset = 0;
	qalGetSourcei( s.id, AL_SAMPLE_OFFSET, &offset );
	return (std::max)( 0, s.queuedFrames - offset );
}

void StreamReset( int voice )
{
	if ( voice >= int( sources.size() ) || !sources[ size_t( voice ) ].made ) {
		return;
	}
	Source &s = sources[ size_t( voice ) ];
	DropStreamBuffers( s );
	s.stream    = true;
	s.streamEnd = false;
	s.started   = false;
}

void StreamEnd( int voice )
{
	SourceFor( voice ).streamEnd = true;
}

int Render( float *out, int frames )
{
	if ( !device || !loopback || frames <= 0 ) {
		return 0;
	}
	qalcRenderSamplesSOFT( device, out, frames );
	return frames;
}

int ReadBack( int voice, float origin[ 3 ], float *gain, int *state )
{
	if ( voice >= int( sources.size() ) || !sources[ size_t( voice ) ].made || sources[ size_t( voice ) ].generation < 0 ) {
		return 0;
	}
	const Source &s = sources[ size_t( voice ) ];
	ALfloat       p[ 3 ] = {0, 0, 0};
	qalGetSourcef( s.id, AL_GAIN, gain );
	LPALGETSOURCE3F get3f = reinterpret_cast<LPALGETSOURCE3F>( LibrarySymbol( "alGetSource3f" ) );
	if ( get3f ) {
		get3f( s.id, AL_POSITION, &p[ 0 ], &p[ 1 ], &p[ 2 ] );
	}
	// OpenAL (x right, y up, z back) to the game's axes
	origin[ 0 ] = -p[ 2 ];
	origin[ 1 ] = -p[ 0 ];
	origin[ 2 ] = p[ 1 ];
	const ALint st = SourceState( s );
	*state = st == AL_PAUSED ? SND_VOICE_PAUSED : st == AL_PLAYING ? SND_VOICE_PLAYING : SND_VOICE_FREE;
	return 1;
}

void Stats( sndBackendStats_t *out )
{
	out->sources = 0;
	for ( const Source &s : sources ) {
		out->sources += s.made ? 1 : 0;
	}
	out->buffers         = buffersAlive;
	out->streamUnderruns = underruns;
	ALCint hrtf          = 0;
	if ( device && !loopback ) {
		qalcGetIntegerv( device, ALC_HRTF_SOFT, 1, &hrtf );
	}
	out->hrtf         = hrtf;
	out->headTracking = 0;
}

} // namespace

extern "C" const sndBackend_t snd_openal = {
	"openal",  Open,         Close,       DeviceName,   Connected,  Reopen,     ListDevices,
	BufferCreate, BufferFree, Update,     VoiceDone,    VoiceTime,  StreamQueue, StreamQueued,
	StreamReset,  StreamEnd,  Render,     Stats,      ReadBack,
	nullptr,      nullptr,    nullptr, // no geometric acoustics
};
