// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - the sound core (chunks 7.1 to 7.6).
//
// FAKK2 shipped on the Miles Sound System 6. This core keeps the behaviour
// the game and its data expect and hands the result to a back end
// (snd_backend.h): OpenAL Soft everywhere, PHASE as an option on macOS.
//
// The channel model (Ritual's Sound System document and the game's
// q_shared.h). A sound plays on an entity's channel. CHAN_AUTO always takes
// a voice of its own; any other channel holds one sound per entity, so a new
// sound there stops the old one, and S_StopSound(entity, channel) stops it.
// A sound with no origin follows its entity (S_UpdateEntity). Sounds of the
// listener's own entity, those played with S_StartLocalSound (the
// interface's, and the client game's local sounds), and those sound0.txt
// marks `localsound` play at the listener without position. The channel
// alone does not: other creatures' footsteps come on CHAN_LOCAL and are
// heard where they walk, as in Quake III, whose channels FAKK2 kept.
//
// Volume and minimum distance below 0 take the sound's entry in
// global/sound0.txt, else that file's defaults (defaultvolume,
// defaultmindist), else 1 and 160. Past the minimum distance the volume
// halves each time the distance doubles.
//
// Looping sounds are asked for afresh every frame (S_ClearLoopingSounds, then
// S_AddLoopingSound for each); the core keeps a voice per loop across frames,
// matching each request to the nearest voice playing that sound.
//
// Voices: two for the music (snd_music.cpp), then s_voices for sounds. When
// all are busy, a new sound takes the oldest one-shot that is not dialogue;
// looping sounds take a one-shot's voice before giving up, so 64 one-shots
// never silence the ambience (T7.7).
#include "snd_local.h"
#include "snd_geometry.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <chrono>
#include <map>
#include <memory>
#include <unordered_map>

extern "C" {
const char *Alias_FindRandom( const char *alias ); // engine/fakkcompat/fc_alias.c
}

namespace snd {
namespace {

constexpr int   kMaxEntities      = MAX_GENTITIES;
constexpr float kDefaultVolume    = 1.0f;
constexpr float kDefaultMinDist   = 160.0f;
constexpr float kLevelWideMinDist = 10000.0f; // the game's LEVEL_WIDE_MIN_DIST: script dialogue, the intro's narrator
constexpr int   kStreamChunk      = 4096;   // frames decoded at a time
constexpr int   kDeviceCheckMs    = 500;

struct Entity {
	vec3_t origin      = {0, 0, 0};
	vec3_t velocity    = {0, 0, 0};
	bool   useListener = false;
	bool   known       = false;
};

struct LoopRequest {
	vec3_t origin;
	vec3_t velocity;
	int    sfx;
	float  volume;
	float  minDist;
};

const sndBackend_t *backend = nullptr;
bool                started = false;   // S_Init ran
bool                opened  = false;   // a back end is open

cvar_t *s_initsound, *s_volume, *s_musicvolume, *s_dialogvolume, *s_ambientvolume, *s_voices, *s_backend,
	*s_device, *s_khz, *s_reverb, *s_speaker_type, *s_hrtf, *s_headtracking, *s_underwater, *s_loopback,
	*s_loopbackRate, *s_loopbackChannels, *s_loopbackKeep, *s_show, *s_streamAhead, *s_phasegeometry,
	*s_phasereflections, *s_occlusion, *s_phasereverb;

// The level's walls (chunk 7.14), for a back end with geometric acoustics.
// Built from the map when the level loads and a back end wants it, kept
// across snd_restart, let go when the level ends.
constexpr float                  kGeometryCell = 0.0f; // no clustering: walls stay where they are
std::string                      levelBsp;              // "maps/x.bsp" of the level, or ""
std::unique_ptr<snd::Geometry>   levelGeometry;
std::vector<sndSubmodelPlace_t>  submodelPlaces;

std::vector<Sfx>                     sfxList(1); // 0 is no sound
std::unordered_map<std::string, int> sfxByName;
int                                  sequence = 1;

std::unordered_map<std::string, SoundDefaults> soundDefaults;
float defaultVolume  = kDefaultVolume;
float defaultMinDist = kDefaultMinDist;
bool  defaultsRead   = false;

Voice                    voices[ SND_MAX_VOICES ];
int                      voiceCount = kSongVoices;
std::vector<Entity>      entities( kMaxEntities );
std::vector<LoopRequest> loopRequests;

int               listenerEnt = -1;
sndListener_t     listener{};
sndEnvironment_t  environment{};
float             ambientLevel = 1;
bool              worldPaused  = false;

int64_t clockMs          = 0;
int64_t lastDeviceCheck  = 0;
double  loopbackPending  = 0;
std::vector<float> loopbackFrames;

std::string Normalize( const char *name )
{
	std::string out = name ? name : "";
	for ( char &c : out ) {
		c = c == '\\' ? '/' : char( std::tolower( static_cast<unsigned char>( c ) ) );
	}
	while ( !out.empty() && out[ 0 ] == '/' ) {
		out.erase( 0, 1 );
	}
	return out;
}

bool ReadFile( const std::string &name, std::vector<uint8_t> &out )
{
	void *data = nullptr;
	const long size = FS_ReadFileEx( name.c_str(), &data, qtrue );
	if ( size <= 0 || !data ) {
		if ( data ) {
			FS_FreeFile( data );
		}
		return false;
	}
	out.assign( static_cast<uint8_t *>( data ), static_cast<uint8_t *>( data ) + size );
	FS_FreeFile( data );
	return true;
}

// --- global/sound0.txt -------------------------------------------------------

// The file Ritual's Sound System document describes: defaultmindist,
// defaultvolume, $define NAME value (used as $NAME$), then `sound <file>`
// followed by its settings: mindist, volume, localsound, loopstart, loopend,
// maxnumber, maxfactor. Unknown words are printed and skipped.
void ParseSoundDefaults()
{
	std::vector<uint8_t> bytes;
	if ( !ReadFile( "global/sound0.txt", bytes ) ) {
		return;
	}
	std::vector<fakk::ScriptToken> tokens;
	std::string                    error;
	if ( !fakk::Tokenize( std::string_view( reinterpret_cast<const char *>( bytes.data() ), bytes.size() ), tokens,
	                      &error ) ) {
		Com_Printf( "sound0.txt: %s\n", error.c_str() );
		return;
	}
	std::map<std::string, std::string> defines;
	auto expand = [&]( const std::string &in ) {
		std::string out;
		for ( size_t i = 0; i < in.size(); ) {
			if ( in[ i ] == '$' ) {
				const size_t close = in.find( '$', i + 1 );
				if ( close != std::string::npos ) {
					auto it = defines.find( Normalize( in.substr( i + 1, close - i - 1 ).c_str() ) );
					if ( it != defines.end() ) {
						out += it->second;
						i = close + 1;
						continue;
					}
				}
			}
			out += in[ i++ ];
		}
		return out;
	};
	auto number = [&]( size_t &i, float &out ) {
		if ( i + 1 >= tokens.size() ) {
			return false;
		}
		out = float( atof( expand( tokens[ ++i ].text ).c_str() ) );
		return true;
	};
	SoundDefaults *current = nullptr;
	for ( size_t i = 0; i < tokens.size(); i++ ) {
		const std::string word = Normalize( tokens[ i ].text.c_str() );
		float             value = 0;
		if ( word == "$define" && i + 2 < tokens.size() ) {
			defines[ Normalize( tokens[ i + 1 ].text.c_str() ) ] = tokens[ i + 2 ].text;
			i += 2;
		} else if ( word == "defaultmindist" && number( i, value ) ) {
			defaultMinDist = value;
		} else if ( word == "defaultvolume" && number( i, value ) ) {
			defaultVolume = value;
		} else if ( word == "sound" && i + 1 < tokens.size() ) {
			current = &soundDefaults[ Normalize( expand( tokens[ ++i ].text ).c_str() ) ];
		} else if ( !current ) {
			Com_DPrintf( "sound0.txt: '%s' before any sound\n", tokens[ i ].text.c_str() );
		} else if ( word == "mindist" && number( i, value ) ) {
			current->minDist = value;
		} else if ( word == "volume" && number( i, value ) ) {
			current->volume = value;
		} else if ( word == "localsound" ) {
			current->local = true;
		} else if ( word == "loopstart" && number( i, value ) ) {
			current->loopStart = int( value );
		} else if ( word == "loopend" && number( i, value ) ) {
			current->loopEnd = int( value );
		} else if ( word == "maxnumber" && number( i, value ) ) {
			current->maxNumber = int( value );
		} else if ( word == "maxfactor" && number( i, value ) ) {
			current->maxFactor = value;
		} else {
			Com_DPrintf( "sound0.txt: unknown word '%s' (line %d)\n", tokens[ i ].text.c_str(), tokens[ i ].line );
		}
	}
}

// Sounds the port plays louder than their volume (BUG-008): Angus's lines in
// landersroost's basement cinematic. His recordings sit about 4 dB under
// Julie's (mean -15 dB against -11 dB, both peaking at 0), and play-testing
// heard him too low beside her; 1.6 is +4 dB. They stay placed where he stands.
struct Boost {
	const char *name;
	float       gain;
};
const Boost kBoosts[] = {
	{ "sound/dialog/eden/angus/cover.mp3", 1.6f },    { "sound/dialog/eden/angus/blowrock.mp3", 1.6f },
	{ "sound/dialog/eden/angus/fuses.mp3", 1.6f },    { "sound/dialog/eden/angus/volatile.mp3", 1.6f },
	{ "sound/dialog/eden/angus/blast.mp3", 1.6f },    { "sound/dialog/eden/angus/nectar.mp3", 1.6f },
};

void ReadSoundDefaults()
{
	defaultsRead = true;
	soundDefaults.clear();
	defaultVolume  = kDefaultVolume;
	defaultMinDist = kDefaultMinDist;
	ParseSoundDefaults();
	for ( const Boost &b : kBoosts ) {
		soundDefaults[ Normalize( b.name ) ].boost = b.gain;
	}
}

// --- sounds ------------------------------------------------------------------

bool LoadSfx( Sfx &sfx )
{
	if ( sfx.loaded || sfx.failed ) {
		return sfx.loaded;
	}
	if ( !opened ) {
		return false;
	}
	std::vector<uint8_t> bytes;
	fakk::Sound          sound;
	std::string          error;
	if ( !ReadFile( sfx.name, bytes ) ) {
		Com_DPrintf( S_COLOR_YELLOW "WARNING: sound %s not found\n", sfx.name.c_str() );
		sfx.failed = true;
		return false;
	}
	if ( !fakk::DecodeSound( bytes.data(), bytes.size(), sound, &error ) || sound.frames() == 0 ) {
		if ( error.empty() ) {
			// sound/misc/null.wav and its like: a deliberate silence
			sfx.failed = true;
			return false;
		}
		Com_Printf( S_COLOR_YELLOW "WARNING: sound %s: %s\n", sfx.name.c_str(), error.c_str() );
		sfx.failed = true;
		return false;
	}
	int loopStart = sfx.defaults.loopStart;
	int loopEnd   = sfx.defaults.loopEnd;
	if ( loopStart < 0 && sound.loopStart >= 0 ) {
		loopStart = int( sound.loopStart );
	}
	if ( loopStart >= int( sound.frames() ) ) {
		loopStart = -1;
	}
	if ( loopEnd > int( sound.frames() ) || ( loopEnd >= 0 && loopEnd <= loopStart ) ) {
		loopEnd = -1;
	}
	sfx.buffer = backend->BufferCreate( sound.samples.data(), int( sound.frames() ), sound.channels, int( sound.rate ),
	                                    loopStart, loopEnd );
	if ( sfx.buffer < 0 ) {
		Com_Printf( S_COLOR_YELLOW "WARNING: sound %s: the back end refused it\n", sfx.name.c_str() );
		sfx.failed = true;
		return false;
	}
	sfx.rate     = int( sound.rate );
	sfx.channels = sound.channels;
	sfx.frames   = sound.frames();
	sfx.cueStart = sound.loopStart;
	sfx.loaded   = true;
	return true;
}

void UnloadSfx( Sfx &sfx )
{
	if ( sfx.loaded && opened && sfx.buffer >= 0 ) {
		backend->BufferFree( sfx.buffer );
	}
	sfx.buffer = -1;
	sfx.loaded = false;
	sfx.failed = false;
}

// Dialogue is many files used once each; it loads when first played.
bool LoadsLazily( const Sfx &sfx )
{
	return sfx.name.compare( 0, 13, "sound/dialog/" ) == 0;
}

// --- voices ------------------------------------------------------------------

void FreeVoice( Voice &v )
{
	v.kind    = VoiceKind::None;
	v.sfx     = 0;
	v.entnum  = -1;
	v.matched = false;
	v.submitted = false;
	v.stream.reset();
	v.streamEnded        = false;
	v.streamQueuedFrames = 0;
	v.out.state          = SND_VOICE_FREE;
	v.out.buffer         = -1;
}

void StopVoiceAt( int index )
{
	Voice &v = voices[ index ];
	if ( v.kind == VoiceKind::None ) {
		return;
	}
	if ( opened && v.out.buffer < 0 && v.stream ) {
		backend->StreamReset( index );
	}
	FreeVoice( v );
}

// A voice for a new sound: a free one, else the oldest one-shot (not
// dialogue), else for a loop the oldest one-shot of any kind.
int AllocVoice( bool forLoop )
{
	for ( int i = kSongVoices; i < voiceCount; i++ ) {
		if ( voices[ i ].kind == VoiceKind::None ) {
			return i;
		}
	}
	int best = -1;
	for ( int pass = 0; pass < 2 && best < 0; pass++ ) {
		for ( int i = kSongVoices; i < voiceCount; i++ ) {
			const Voice &v = voices[ i ];
			if ( v.kind != VoiceKind::Sound || v.ui ) {
				continue;
			}
			if ( pass == 0 && v.group == GROUP_DIALOG ) {
				continue;
			}
			if ( best < 0 || v.started < voices[ best ].started ) {
				best = i;
			}
		}
		if ( !forLoop ) {
			break;
		}
	}
	if ( best >= 0 ) {
		StopVoiceAt( best );
	}
	return best;
}

float GroupGain( int group )
{
	const float master = s_volume->value;
	switch ( group ) {
	case GROUP_MUSIC:
		return CvarMusicVolume();
	case GROUP_DIALOG:
		return master * s_dialogvolume->value;
	case GROUP_AMBIENT:
		return master * s_ambientvolume->value * ambientLevel;
	default:
		return master;
	}
}

int GroupFor( int channel, bool loop )
{
	if ( loop ) {
		return GROUP_AMBIENT;
	}
	if ( channel == FCHAN_DIALOG || channel == FCHAN_DIALOG_SECONDARY ) {
		return GROUP_DIALOG;
	}
	if ( channel == FCHAN_MENU ) {
		return GROUP_MENU;
	}
	return GROUP_EFFECTS;
}

const float *EntityOrigin( int entnum )
{
	if ( entnum >= 0 && entnum < kMaxEntities && entities[ size_t( entnum ) ].known ) {
		return entities[ size_t( entnum ) ].origin;
	}
	return nullptr;
}

bool EntityIsListener( int entnum )
{
	if ( entnum < 0 ) {
		return false;
	}
	if ( entnum == listenerEnt ) {
		return true;
	}
	return entnum < kMaxEntities && entities[ size_t( entnum ) ].known && entities[ size_t( entnum ) ].useListener;
}

double DistanceGain( const Voice &v )
{
	if ( v.out.relative ) {
		return 1.0;
	}
	vec3_t d;
	VectorSubtract( v.out.origin, listener.origin, d );
	const double dist = VectorLength( d );
	const double ref  = v.out.minDist > 0 ? v.out.minDist : 1.0;
	return dist <= ref ? 1.0 : ref / dist;
}

// sound0.txt's maxfactor (BUG-016): however many copies of one sound play at
// once, together they are heard no louder than the loudest of them times the
// factor. The retail list gives it to sounds that come in crowds: the flames
// of a creature on fire (factor 1; three to a large creature, each at 0.8),
// waterfalls, a swarm's buzzing, a horde's breathing. Without it every copy
// added its full volume, and a burning creature played over everything else.
// Ritual's later engine (openmohaa's snd_openal_new.cpp) caps the summed
// volume of a sound's loops the same way; F.A.K.K.2's list also sets the
// factor on sounds that never loop, so here every copy counts.
void LimitCopies()
{
	for ( int i = kSongVoices; i < voiceCount; i++ ) {
		const Voice &first = voices[ i ];
		if ( first.kind != VoiceKind::Sound && first.kind != VoiceKind::Loop ) {
			continue;
		}
		if ( first.sfx <= 0 || size_t( first.sfx ) >= sfxList.size() ) {
			continue;
		}
		const float factor = sfxList[ size_t( first.sfx ) ].defaults.maxFactor;
		if ( factor < 1 ) {
			continue;
		}
		double total = 0, loudest = 0;
		bool   seen  = false; // an earlier voice has dealt with this sound
		for ( int j = kSongVoices; j < voiceCount; j++ ) {
			const Voice &v = voices[ j ];
			if ( v.sfx != first.sfx || ( v.kind != VoiceKind::Sound && v.kind != VoiceKind::Loop ) ) {
				continue;
			}
			if ( j < i ) {
				seen = true;
				break;
			}
			const double heard = double( v.out.gain ) * DistanceGain( v );
			total             += heard;
			loudest            = std::max( loudest, heard );
		}
		if ( seen || total <= loudest * factor || total <= 0 ) {
			continue;
		}
		const float scale = float( loudest * factor / total );
		for ( int j = i; j < voiceCount; j++ ) {
			Voice &v = voices[ j ];
			if ( v.sfx == first.sfx && ( v.kind == VoiceKind::Sound || v.kind == VoiceKind::Loop ) ) {
				v.out.gain *= scale;
			}
		}
	}
}

// Sets a voice's back-end state from the core's.
void Spatialize( Voice &v )
{
	if ( v.kind == VoiceKind::Song ) {
		v.out.relative = 1;
		v.out.world    = 0;
		VectorClear( v.out.origin );
		return;
	}
	if ( v.local || EntityIsListener( v.entnum ) ) {
		v.out.relative = 1;
		VectorClear( v.out.origin );
	} else {
		v.out.relative = 0;
		const float *at = v.fixed ? v.origin : EntityOrigin( v.entnum );
		if ( !at ) {
			at = v.origin; // an entity not seen yet: where the sound started
		}
		VectorCopy( at, v.out.origin );
	}
	v.out.world = v.ui ? 0 : 1;
	if ( v.entnum >= 0 && v.entnum < kMaxEntities && !v.fixed ) {
		VectorCopy( entities[ size_t( v.entnum ) ].velocity, v.out.velocity );
	} else {
		VectorClear( v.out.velocity );
	}
}

// --- streams -----------------------------------------------------------------

void FeedStream( int index )
{
	Voice &v = voices[ index ];
	if ( !v.stream || v.streamEnded || !opened ) {
		return;
	}
	const int rate     = int( v.stream->rate() );
	const int channels = v.stream->channels();
	const int ahead    = int( float( rate ) * std::max( 0.1f, s_streamAhead->value ) );
	int16_t   chunk[ kStreamChunk * 2 ];
	// bounded: a back end that never counts its queue up cannot hang the game
	for ( int guard = ahead / kStreamChunk + 4; guard > 0 && backend->StreamQueued( index ) < ahead; guard-- ) {
		size_t n = v.stream->read( chunk, kStreamChunk );
		if ( n == 0 ) {
			if ( v.streamLoop && v.stream->frames() > 0 ) {
				const int64_t start = v.stream->loopStart() >= 0 ? v.stream->loopStart() : 0;
				v.stream->seek( uint64_t( start ) );
				n = v.stream->read( chunk, kStreamChunk );
			}
			if ( n == 0 ) {
				v.streamEnded = true;
				backend->StreamEnd( index );
				break;
			}
		}
		backend->StreamQueue( index, chunk, int( n ), channels, rate );
		v.streamQueuedFrames += n;
	}
}

// --- the loopback capture -------------------------------------------------------

void RenderLoopback( int msec )
{
	if ( !opened || !s_loopback->integer || !backend->Render ) {
		return;
	}
	const int rate     = s_loopbackRate->integer > 0 ? s_loopbackRate->integer : 22050;
	const int channels = s_loopbackChannels->integer == 2 ? 2 : 1;
	loopbackPending += double( rate ) * msec / 1000.0;
	const int frames = int( loopbackPending );
	if ( frames <= 0 ) {
		return;
	}
	loopbackPending -= frames;
	const size_t at = loopbackFrames.size();
	loopbackFrames.resize( at + size_t( frames ) * size_t( channels ) );
	backend->Render( loopbackFrames.data() + at, frames );
	const size_t keep = size_t( std::max( 0.0f, s_loopbackKeep->value ) * float( rate ) ) * size_t( channels );
	if ( loopbackFrames.size() > keep ) {
		loopbackFrames.erase( loopbackFrames.begin(), loopbackFrames.end() - std::ptrdiff_t( keep ) );
	}
}

// --- opening and closing the back end -------------------------------------------

// The latched settings: registered at start-up and again at snd_restart,
// which is when Cvar_Get applies a value set since (the menus' Apply).
void RegisterLatchedCvars()
{
	s_voices           = Cvar_Get( "s_voices", "96", CVAR_ARCHIVE | CVAR_LATCH );
#ifdef FAKK2_HAVE_PHASE
	// PHASE is the macOS default; it falls back to OpenAL Soft if it cannot start
	s_backend          = Cvar_Get( "s_backend", "phase", CVAR_ARCHIVE | CVAR_LATCH );
#else
	s_backend          = Cvar_Get( "s_backend", "openal", CVAR_ARCHIVE | CVAR_LATCH );
#endif
	s_khz              = Cvar_Get( "s_khz", "44", CVAR_ARCHIVE | CVAR_LATCH );
	s_speaker_type     = Cvar_Get( "s_speaker_type", "0", CVAR_ARCHIVE | CVAR_LATCH );
	s_hrtf             = Cvar_Get( "s_hrtf", "-1", CVAR_ARCHIVE | CVAR_LATCH );
	s_headtracking     = Cvar_Get( "s_headtracking", "0", CVAR_ARCHIVE | CVAR_LATCH );
	// PHASE and the level's walls: 0 none (an empty world); 1 the game's
	// collision model lowers sounds behind walls, down to s_occlusion; 2
	// PHASE's own occluders and early reflections, at PHASE's strength
	s_phasegeometry    = Cvar_Get( "s_phasegeometry", "1", CVAR_ARCHIVE | CVAR_LATCH );
}

// PHASE's occluders (s_phasegeometry 2)
bool WantsGeometry()
{
	return opened && backend->LoadGeometry && s_phasegeometry->integer == 2;
}

// --- occlusion by the collision model (s_phasegeometry 1) -------------------------
//
// Four rays from the listener to the sound: at the body (16 units up, past
// an actor's feet on the floor), the head (40 up) and 16 units either side.
// Each stops 8 units short of the sound, so a sound against a wall is in
// front of it. The share of rays a solid brush stops (the world, or a door
// or platform) lowers the gain toward s_occlusion; the gain eases there over
// kOcclusionEaseMs. A few voices a frame are traced, round robin; a new
// sound is traced when it starts.
//
// A door's sounds come from the door itself: its one-shots from its middle
// (on its entity), its loop from its origin (on no entity, cg_ents.c). So a
// door or platform never occludes a sound of its entity, nor one within 16
// units of its bounds. A door that slides up into the wall above its doorway
// carries its sounds into solid rock; a sound inside a solid is first moved
// toward the listener until it is out, at most kOcclusionWalkOut units.

constexpr int   kOcclusionPerFrame = 16;
constexpr float kOcclusionEaseMs   = 150.0f;
constexpr float kOcclusionNear     = 16.0f;
constexpr float kOcclusionWalkOut  = 160.0f;
int             occlusionNext      = kSongVoices;

bool TracedOcclusion()
{
	return opened && backend->LoadGeometry && s_phasegeometry->integer == 1 && !levelBsp.empty() &&
	       CM_NumInlineModels() > 0;
}

// The sound is the inline model's own: on its entity, or at its bounds.
bool OwnSubmodel( const sndSubmodelPlace_t &p, int entnum, const vec3_t at )
{
	if ( p.entnum == entnum && entnum >= 0 ) {
		return true;
	}
	vec3_t mins, maxs;
	CM_ModelBounds( CM_InlineModel( p.submodel ), mins, maxs );
	if ( VectorCompare( p.angles, vec3_origin ) ) {
		for ( int i = 0; i < 3; i++ ) {
			if ( at[ i ] < p.origin[ i ] + mins[ i ] - kOcclusionNear || at[ i ] > p.origin[ i ] + maxs[ i ] + kOcclusionNear ) {
				return false;
			}
		}
		return true;
	}
	// turned: the sphere about its origin that holds it whatever the angles
	float radius = 0;
	for ( int i = 0; i < 3; i++ ) {
		const float a = std::max( std::fabs( mins[ i ] ), std::fabs( maxs[ i ] ) );
		radius += a * a;
	}
	vec3_t d;
	VectorSubtract( at, p.origin, d );
	return VectorLength( d ) <= std::sqrt( radius ) + kOcclusionNear;
}

bool RayBlocked( const vec3_t from, const vec3_t to, const std::vector<int> &movers )
{
	const vec3_t zero = { 0, 0, 0 };
	trace_t      t;
	CM_BoxTrace( &t, from, to, zero, zero, 0, CONTENTS_SOLID, 0 );
	if ( t.startsolid ) {
		return false; // the listener is in a wall (noclip): no occlusion
	}
	if ( t.fraction < 1 ) {
		return true;
	}
	for ( int i : movers ) {
		const sndSubmodelPlace_t &p = submodelPlaces[ size_t( i ) ];
		CM_TransformedBoxTrace( &t, from, to, zero, zero, CM_InlineModel( p.submodel ), CONTENTS_SOLID, p.origin,
		                        p.angles, 0 );
		if ( t.fraction < 1 && !t.startsolid ) {
			return true;
		}
	}
	return false;
}

// Speech: a dialogue channel, or a recording under sound/dialog/ however it
// was started (BUG-015).
bool IsSpeech( const Voice &v )
{
	if ( v.group == GROUP_DIALOG ) {
		return true;
	}
	if ( v.sfx <= 0 || size_t( v.sfx ) >= sfxList.size() ) {
		return false;
	}
	return sfxList[ size_t( v.sfx ) ].name.compare( 0, 13, "sound/dialog/" ) == 0;
}

// The share of the rays to the voice that walls stop, 0 to 1.
float BlockedShare( const Voice &v )
{
	vec3_t at;
	VectorCopy( v.out.origin, at );
	vec3_t d;
	VectorSubtract( at, listener.origin, d );
	if ( VectorLength( d ) < 48 ) {
		return 0;
	}
	// out of a solid, toward the listener
	if ( CM_PointContents( at, 0 ) & CONTENTS_SOLID ) {
		vec3_t toward;
		VectorSubtract( listener.origin, at, toward );
		const float length = VectorNormalize( toward );
		for ( float step = 8; step <= std::min( kOcclusionWalkOut, length ); step += 8 ) {
			vec3_t p;
			VectorMA( v.out.origin, step, toward, p );
			if ( !( CM_PointContents( p, 0 ) & CONTENTS_SOLID ) ) {
				VectorCopy( p, at );
				break;
			}
		}
	}
	// the doors and platforms that may stand between: not the sound's own
	std::vector<int> movers;
	const int        models = CM_NumInlineModels();
	for ( size_t i = 0; i < submodelPlaces.size(); i++ ) {
		const sndSubmodelPlace_t &p = submodelPlaces[ i ];
		if ( p.submodel > 0 && p.submodel < models && !OwnSubmodel( p, v.entnum, v.out.origin ) ) {
			movers.push_back( int( i ) );
		}
	}
	vec3_t side = { -d[ 1 ], d[ 0 ], 0 };
	if ( VectorNormalize( side ) < 1e-3f ) {
		VectorSet( side, 1, 0, 0 );
	}
	static const float rays[ 4 ][ 2 ] = { { 0, 16 }, { 0, 40 }, { -16, 24 }, { 16, 24 } }; // side, up
	int blocked = 0;
	for ( const auto &r : rays ) {
		vec3_t end;
		VectorMA( at, r[ 0 ], side, end );
		end[ 2 ] += r[ 1 ];
		if ( CM_PointContents( end, 0 ) & CONTENTS_SOLID ) {
			VectorCopy( at, end ); // a ceiling or a wall there: the sound itself
		}
		vec3_t back;
		VectorSubtract( listener.origin, end, back );
		const float length = VectorNormalize( back );
		VectorMA( end, std::min( 8.0f, length ), back, end );
		blocked += RayBlocked( listener.origin, end, movers ) ? 1 : 0;
	}
	return float( blocked ) / 4.0f;
}

// Eases the voice's occlusion and returns its gain factor.
float Occlusion( Voice &v, int msec, int *budget )
{
	const float floor = std::clamp( s_occlusion->value, 0.0f, 1.0f );
	if ( v.occlusionGen != v.out.generation ) {
		v.occlusionTarget = 1 - ( 1 - floor ) * BlockedShare( v );
		v.occlusion       = v.occlusionTarget; // a new sound starts where it should be
		v.occlusionGen    = v.out.generation;
	} else if ( *budget > 0 ) {
		v.occlusionTarget = 1 - ( 1 - floor ) * BlockedShare( v );
		( *budget )--;
	}
	const float step = float( msec ) / kOcclusionEaseMs;
	if ( v.occlusion < v.occlusionTarget ) {
		v.occlusion = std::min( v.occlusionTarget, v.occlusion + step );
	} else {
		v.occlusion = std::max( v.occlusionTarget, v.occlusion - step );
	}
	return v.occlusion;
}

// Hands the back end the level's walls, building them first if need be.
void HandGeometry()
{
	if ( !WantsGeometry() ) {
		return;
	}
	if ( !levelGeometry && !levelBsp.empty() ) {
		std::vector<uint8_t> bytes;
		fakk::BspMap         map;
		std::string          why;
		auto                 geometry = std::make_unique<snd::Geometry>();
		snd::GeometryStats   stats;
		const auto           start    = std::chrono::steady_clock::now();
		if ( !ReadFile( levelBsp, bytes ) || !fakk::LoadBsp( bytes.data(), bytes.size(), map, &why ) ||
		     !snd::BuildGeometry( map, kGeometryCell, *geometry, &stats ) ) {
			Com_Printf( S_COLOR_YELLOW "Sound: no walls from %s %s\n", levelBsp.c_str(), why.c_str() );
			levelBsp.clear();
			return;
		}
		const double ms = std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - start ).count();
		Com_DPrintf( "Sound: %s: %d triangles of walls from %d (%d models), %.1f ms\n", levelBsp.c_str(),
		             stats.trianglesOut, stats.trianglesIn, stats.meshes, ms );
		levelGeometry = std::move( geometry );
	}
	backend->LoadGeometry( levelGeometry ? &levelGeometry->c : nullptr );
	if ( backend->PlaceSubmodels && levelGeometry ) {
		backend->PlaceSubmodels( submodelPlaces.data(), int( submodelPlaces.size() ) );
	}
}

const sndBackend_t *ChooseBackend()
{
#ifdef FAKK2_HAVE_PHASE
	if ( !Q_stricmp( s_backend->string, "phase" ) && !s_loopback->integer ) {
		return &snd_phase;
	}
#endif
	if ( Q_stricmp( s_backend->string, "openal" ) && Q_stricmp( s_backend->string, "phase" ) ) {
		Com_Printf( "s_backend %s is unknown; using openal\n", s_backend->string );
	}
	return &snd_openal;
}

bool OpenBackend()
{
	sndOpenParams_t params{};
	params.device       = s_device->string;
	params.loopback     = s_loopback->integer;
	params.rate         = s_loopback->integer ? ( s_loopbackRate->integer > 0 ? s_loopbackRate->integer : 22050 )
	                                          : ( s_khz->integer >= 44 ? 44100 : s_khz->integer >= 22 ? 22050 : 11025 );
	params.channels     = s_loopbackChannels->integer == 2 ? 2 : 1;
	params.hrtf         = s_hrtf->integer >= 0 ? s_hrtf->integer : ( s_speaker_type->integer == 1 ? 1 : -1 );
	params.headTracking = s_headtracking->integer;
	params.maxVoices    = voiceCount;
	params.geometry     = s_phasegeometry->integer == 2;

	backend = ChooseBackend();
	if ( backend->Open( &params ) ) {
		opened = true;
	} else if ( backend != &snd_openal ) {
		Com_Printf( "Sound: %s could not start; falling back to OpenAL Soft\n", backend->name );
		backend = &snd_openal;
		opened  = backend->Open( &params ) != 0;
	}
	if ( !opened ) {
		Com_Printf( S_COLOR_YELLOW "Sound: no back end started; the game is silent\n" );
		backend = nullptr;
		return false;
	}
	Com_Printf( "Sound: %s on %s\n", backend->name, backend->DeviceName() );
	s_device->modified = qfalse;
	HandGeometry();
	return true;
}

void CloseBackend()
{
	if ( !opened ) {
		return;
	}
	for ( int i = 0; i < SND_MAX_VOICES; i++ ) {
		StopVoiceAt( i );
	}
	for ( Sfx &sfx : sfxList ) {
		UnloadSfx( sfx );
	}
	backend->Close();
	opened  = false;
	backend = nullptr;
	loopbackFrames.clear();
	loopbackPending = 0;
}

void FollowDevice()
{
	if ( !opened || s_loopback->integer ) {
		return;
	}
	if ( s_device->modified ) {
		s_device->modified = qfalse;
		if ( !backend->Reopen( s_device->string ) ) {
			Com_Printf( "Sound: could not open device '%s'; staying on %s\n", s_device->string, backend->DeviceName() );
		} else {
			Com_Printf( "Sound: now on %s\n", backend->DeviceName() );
		}
	}
	if ( clockMs - lastDeviceCheck < kDeviceCheckMs ) {
		return;
	}
	lastDeviceCheck = clockMs;
	if ( !backend->Connected() ) {
		// unplugged, or the system default moved: back onto the default
		if ( backend->Reopen( "" ) || backend->Reopen( s_device->string ) ) {
			Com_Printf( "Sound: output changed; now on %s\n", backend->DeviceName() );
		}
	}
}

// --- commands -----------------------------------------------------------------

void Restart_f()
{
	if ( !started ) {
		return;
	}
	Music_StopAll();
	CloseBackend();
	RegisterLatchedCvars(); // values picked in the menus take effect now
	voiceCount = kSongVoices + std::clamp( s_voices->integer, 16, SND_MAX_VOICES - kSongVoices );
	OpenBackend();
	if ( opened ) {
		for ( Sfx &sfx : sfxList ) {
			if ( !sfx.name.empty() && sfx.sequence == sequence && !LoadsLazily( sfx ) ) {
				LoadSfx( sfx );
			}
		}
	}
	Music_Restarted();
}

void Voices_f()
{
	int active = 0;
	for ( int i = 0; i < voiceCount; i++ ) {
		sndVoiceInfo_t info;
		S_VoiceInfo( i, &info );
		if ( !info.active ) {
			continue;
		}
		active++;
		const Voice &v = voices[ i ];
		Com_Printf( "sndvoice %d %s ent %d chan %d loop %d music %d paused %d gain %.3f dist %.3f time %.3f occ %.2f "
		            "at %.0f %.0f %.0f\n",
		            i, info.name, info.entnum, info.channel, info.loop, info.music, info.paused, info.gain,
		            info.distanceGain, info.time, v.occlusion, v.out.origin[ 0 ], v.out.origin[ 1 ], v.out.origin[ 2 ] );
		float backOrigin[ 3 ], backGain = 0;
		int   backState = 0;
		if ( S_BackendReadBack( i, backOrigin, &backGain, &backState ) ) {
			Com_Printf( "sndback %d gain %.3f state %d at %.0f %.0f %.0f\n", i, backGain, backState, backOrigin[ 0 ],
			            backOrigin[ 1 ], backOrigin[ 2 ] );
		}
	}
	int sources = 0, buffers = 0, underruns = 0;
	S_BackendStats( &sources, &buffers, &underruns );
	Com_Printf( "sndstats voices %d sources %d buffers %d underruns %d backend %s listener %.0f %.0f %.0f\n", active,
	            sources, buffers, underruns, S_BackendName(), listener.origin[ 0 ], listener.origin[ 1 ],
	            listener.origin[ 2 ] );
}

void Devices_f()
{
	if ( !opened ) {
		Com_Printf( "Sound is not running\n" );
		return;
	}
	Com_Printf( "Output devices (s_device):\n" );
	backend->ListDevices( []( const char *name ) { Com_Printf( "  %s\n", name ); } );
	Com_Printf( "Current: %s\n", backend->DeviceName() );
}

void Play_f()
{
	for ( int i = 1; i < Cmd_Argc(); i++ ) {
		S_StartLocalSound( Cmd_Argv( i ), FCHAN_AUTO );
	}
}

void StopSound_f()
{
	S_StopAllSounds();
}

} // namespace

// --- for snd_music.cpp ------------------------------------------------------------

int64_t Now()
{
	return clockMs;
}

Voice &VoiceAt( int index )
{
	return voices[ index ];
}

bool BackendReady()
{
	return opened;
}

bool StartSongVoice( int index, const std::string &file, bool loop, double startSeconds, float gain )
{
	StopVoiceAt( index );
	if ( !opened ) {
		return false;
	}
	std::vector<uint8_t> bytes;
	std::string          error;
	auto                 stream = std::make_unique<fakk::SoundStream>();
	if ( !ReadFile( Normalize( file.c_str() ), bytes ) || !stream->open( std::move( bytes ), &error ) ) {
		Com_DPrintf( "MUSIC: could not start %s %s\n", file.c_str(), error.c_str() );
		return false;
	}
	if ( startSeconds > 0 ) {
		stream->seek( uint64_t( startSeconds * stream->rate() ) );
	}
	Voice &v = voices[ index ];
	v.kind       = VoiceKind::Song;
	v.stream     = std::move( stream );
	v.streamLoop = loop;
	v.group      = GROUP_MUSIC;
	v.volume     = gain;
	v.started    = clockMs;
	v.local      = true;
	v.ui         = true;
	v.out.state      = SND_VOICE_PLAYING;
	v.out.generation++;
	v.submitted = false;
	v.out.buffer     = -1;
	v.out.looping    = 0;
	v.out.minDist    = 1;
	v.out.pitch      = 1;
	backend->StreamReset( index );
	FeedStream( index );
	return true;
}

void StopVoice( int index )
{
	StopVoiceAt( index );
}

double VoiceSeconds( int index )
{
	const Voice &v = voices[ index ];
	if ( v.kind == VoiceKind::None || !opened ) {
		return 0;
	}
	if ( v.kind == VoiceKind::Song && v.stream ) {
		// what the decoder has given minus what is still queued
		const double queued = backend->StreamQueued( index );
		const double pos    = double( v.stream->position() ) - queued;
		return std::max( 0.0, pos ) / v.stream->rate();
	}
	return backend->VoiceTime( index );
}

bool VoiceFinished( int index )
{
	const Voice &v = voices[ index ];
	return v.kind == VoiceKind::None;
}

float CvarMusicVolume()
{
	return s_musicvolume ? s_musicvolume->value : 1.0f;
}

} // namespace snd

using namespace snd;

// --- the C interface --------------------------------------------------------------

extern "C" {

void S_Init( void )
{
	Com_Printf( "------- Sound Initialization -------\n" );
	s_initsound        = Cvar_Get( "s_initsound", "1", 0 );
	s_volume           = Cvar_Get( "s_volume", "1.0", CVAR_ARCHIVE );
	// retail's default is 0.60; play-testing found the music low beside the
	// effects (BUG-016)
	s_musicvolume      = Cvar_Get( "s_musicvolume", "0.75", CVAR_ARCHIVE );
	s_dialogvolume     = Cvar_Get( "s_dialogvolume", "1.0", CVAR_ARCHIVE );
	s_ambientvolume    = Cvar_Get( "s_ambientvolume", "1.0", CVAR_ARCHIVE );
	RegisterLatchedCvars();
	s_device           = Cvar_Get( "s_device", "", CVAR_ARCHIVE );
	s_reverb           = Cvar_Get( "s_reverb", "1", CVAR_ARCHIVE );
	s_underwater       = Cvar_Get( "s_underwater", "1", CVAR_ARCHIVE );
	s_loopback         = Cvar_Get( "s_loopback", "0", CVAR_LATCH );
	s_loopbackRate     = Cvar_Get( "s_loopbackRate", "22050", CVAR_LATCH );
	s_loopbackChannels = Cvar_Get( "s_loopbackChannels", "1", CVAR_LATCH );
	s_loopbackKeep     = Cvar_Get( "s_loopbackKeep", "30", 0 );
	s_show             = Cvar_Get( "s_show", "0", 0 );
	s_streamAhead      = Cvar_Get( "s_streamAhead", "0.5", 0 );
	s_phasereflections = Cvar_Get( "s_phasereflections", "0.5", CVAR_ARCHIVE );
	s_occlusion        = Cvar_Get( "s_occlusion", "0.4", CVAR_ARCHIVE );
	s_phasereverb      = Cvar_Get( "s_phasereverb", "1", CVAR_ARCHIVE );

	Cmd_AddCommand( "snd_restart", Restart_f );
	Cmd_AddCommand( "snd_voices", Voices_f );
	Cmd_AddCommand( "snd_devices", Devices_f );
	Cmd_AddCommand( "play", Play_f );
	Cmd_AddCommand( "stopsound", StopSound_f );

	started    = true;
	voiceCount = kSongVoices + std::clamp( s_voices->integer, 16, SND_MAX_VOICES - kSongVoices );
	Music_Init();
	if ( !s_initsound->integer ) {
		Com_Printf( "Sound: s_initsound 0, not starting\n" );
	} else {
		OpenBackend();
	}
	Com_Printf( "------------------------------------\n" );
}

void S_Shutdown( void )
{
	if ( !started ) {
		return;
	}
	Music_Shutdown();
	CloseBackend();
	levelGeometry.reset();
	levelBsp.clear();
	submodelPlaces.clear();
	sfxList.resize( 1 );
	sfxByName.clear();
	// the loops asked for this frame name sounds the list no longer holds
	// (phase 8: S3, an out-of-range read in S_Update after snd_restart)
	loopRequests.clear();
	soundDefaults.clear();
	defaultsRead = false;
	Cmd_RemoveCommand( "snd_restart" );
	Cmd_RemoveCommand( "snd_voices" );
	Cmd_RemoveCommand( "snd_devices" );
	Cmd_RemoveCommand( "play" );
	Cmd_RemoveCommand( "stopsound" );
	started = false;
}

qboolean S_Started( void )
{
	return opened ? qtrue : qfalse;
}

void S_StopAllSounds( void )
{
	if ( !started ) {
		return;
	}
	Music_StopAll();
	S_StopWorldSounds();
}

void S_StopWorldSounds( void )
{
	if ( !started ) {
		return;
	}
	for ( int i = kSongVoices; i < SND_MAX_VOICES; i++ ) {
		StopVoiceAt( i );
	}
	loopRequests.clear();
	for ( Entity &e : entities ) {
		e = Entity{};
	}
	if ( opened ) {
		static sndVoice_t table[ SND_MAX_VOICES ];
		for ( int i = 0; i < voiceCount; i++ ) {
			table[ i ] = voices[ i ].out;
		}
		backend->Update( table, voiceCount, &listener, &environment );
	}
}

void S_BeginRegistration( void )
{
	sequence++;
	if ( !defaultsRead ) {
		ReadSoundDefaults();
	}
}

sfxHandle_t S_RegisterSound( const char *name )
{
	if ( !started || !name || !name[ 0 ] ) {
		return 0;
	}
	const std::string key = Normalize( name );
	if ( key.size() >= MAX_QPATH ) {
		Com_Printf( S_COLOR_YELLOW "WARNING: sound name too long: %s\n", name );
		return 0;
	}
	if ( !defaultsRead ) {
		ReadSoundDefaults();
	}
	auto it = sfxByName.find( key );
	int  handle;
	if ( it != sfxByName.end() ) {
		handle = it->second;
	} else {
		handle = int( sfxList.size() );
		Sfx sfx;
		sfx.name = key;
		auto d   = soundDefaults.find( key );
		if ( d != soundDefaults.end() ) {
			sfx.defaults = d->second;
		}
		sfxList.push_back( sfx );
		sfxByName.emplace( key, handle );
	}
	Sfx &sfx     = sfxList[ size_t( handle ) ];
	sfx.sequence = sequence;
	if ( !LoadsLazily( sfx ) ) {
		LoadSfx( sfx );
	}
	return handle;
}

void S_EndRegistration( void )
{
	// sounds no level asked for since the last registration are let go
	for ( size_t i = 1; i < sfxList.size(); i++ ) {
		Sfx &sfx = sfxList[ i ];
		if ( sfx.loaded && sfx.sequence < sequence - 1 ) {
			bool inUse = false;
			for ( int v = 0; v < voiceCount; v++ ) {
				inUse = inUse || ( voices[ v ].kind != VoiceKind::None && voices[ v ].sfx == int( i ) );
			}
			if ( !inUse ) {
				UnloadSfx( sfx );
			}
		}
	}
}

static int StartSoundAt( const vec3_t origin, int entnum, int channel, sfxHandle_t handle, float volume, float minDist,
                         bool forceLocal, bool ui )
{
	if ( !opened || handle <= 0 || handle >= int( sfxList.size() ) ) {
		return -1;
	}
	Sfx &sfx = sfxList[ size_t( handle ) ];
	if ( !LoadSfx( sfx ) ) {
		return -1;
	}
	if ( volume < 0 ) {
		volume = sfx.defaults.volume >= 0 ? sfx.defaults.volume : defaultVolume;
	}
	if ( minDist < 0 ) {
		minDist = sfx.defaults.minDist >= 0 ? sfx.defaults.minDist : defaultMinDist;
	}
	volume *= sfx.defaults.boost;
	if ( channel < 0 || channel >= FCHAN_COUNT ) {
		channel = FCHAN_AUTO;
	}
	// one sound per entity channel, but FCHAN_AUTO
	if ( channel != FCHAN_AUTO ) {
		for ( int i = kSongVoices; i < voiceCount; i++ ) {
			Voice &v = voices[ i ];
			if ( v.kind == VoiceKind::Sound && v.entnum == entnum && v.channel == channel ) {
				StopVoiceAt( i );
			}
		}
	}
	// at most maxnumber of one sound at once: the oldest goes
	if ( sfx.defaults.maxNumber > 0 ) {
		for ( ;; ) {
			int count = 0, oldest = -1;
			for ( int i = kSongVoices; i < voiceCount; i++ ) {
				const Voice &v = voices[ i ];
				if ( v.kind == VoiceKind::Sound && v.sfx == handle ) {
					count++;
					if ( oldest < 0 || v.started < voices[ oldest ].started ) {
						oldest = i;
					}
				}
			}
			if ( count < sfx.defaults.maxNumber || oldest < 0 ) {
				break;
			}
			StopVoiceAt( oldest );
		}
	}
	const int index = AllocVoice( false );
	if ( index < 0 ) {
		return -1;
	}
	Voice &v  = voices[ index ];
	v.kind    = VoiceKind::Sound;
	v.sfx     = handle;
	v.entnum  = entnum;
	v.channel = channel;
	v.fixed   = origin != nullptr;
	if ( origin ) {
		VectorCopy( origin, v.origin );
	} else if ( const float *at = EntityOrigin( entnum ) ) {
		VectorCopy( at, v.origin );
	} else {
		VectorCopy( listener.origin, v.origin );
	}
	v.local   = forceLocal || sfx.defaults.local;
	v.ui      = ui || channel == FCHAN_MENU;
	v.volume  = volume;
	v.group   = GroupFor( channel, false );
	v.started = clockMs;
	v.out.state   = SND_VOICE_PLAYING;
	v.out.generation++;
	v.submitted = false;
	v.out.buffer  = sfx.buffer;
	v.out.looping = sfx.defaults.loopEnd > 0 ? 1 : 0; // a loop block repeats until stopped
	v.out.minDist = minDist;
	v.out.pitch   = 1;
	if ( s_show->integer ) {
		Com_Printf( "sound %s ent %d chan %d vol %.2f mindist %.0f\n", sfx.name.c_str(), entnum, channel, volume,
		            minDist );
	}
	return index;
}

void S_StartSound( const vec3_t origin, int entnum, int channel, sfxHandle_t handle, float volume, float minDist )
{
	StartSoundAt( origin, entnum, channel, handle, volume, minDist, false, false );
}

void S_StartLocalSound( const char *name, int channel )
{
	if ( !opened || !name || !name[ 0 ] ) {
		return;
	}
	const char *file = Alias_FindRandom( name );
	if ( !file ) {
		file = name;
	}
	const sfxHandle_t sfx = S_RegisterSound( file );
	if ( sfx ) {
		// the interface's sounds and console plays: at the listener, never paused
		StartSoundAt( nullptr, -1, channel, sfx, -1, -1, true, true );
	}
}

void S_StopSound( int entnum, int channel )
{
	for ( int i = kSongVoices; i < voiceCount; i++ ) {
		Voice &v = voices[ i ];
		if ( v.kind == VoiceKind::Sound && v.entnum == entnum && v.channel == channel ) {
			StopVoiceAt( i );
		}
	}
}

void S_ClearLoopingSounds( void )
{
	loopRequests.clear();
}

void S_AddLoopingSound( const vec3_t origin, const vec3_t velocity, sfxHandle_t sfx, float volume, float minDist )
{
	if ( !opened || sfx <= 0 || sfx >= int( sfxList.size() ) || loopRequests.size() >= 1024 ) {
		return;
	}
	const Sfx &s = sfxList[ size_t( sfx ) ];
	LoopRequest r;
	VectorCopy( origin, r.origin );
	if ( velocity ) {
		VectorCopy( velocity, r.velocity );
	} else {
		VectorClear( r.velocity );
	}
	r.sfx     = sfx;
	r.volume  = volume >= 0 ? volume : ( s.defaults.volume >= 0 ? s.defaults.volume : defaultVolume );
	r.minDist = minDist >= 0 ? minDist : ( s.defaults.minDist >= 0 ? s.defaults.minDist : defaultMinDist );
	loopRequests.push_back( r );
}

void S_Respatialize( int entnum, const vec3_t origin, vec3_t axis[ 3 ] )
{
	listenerEnt = entnum;
	VectorCopy( origin, listener.origin );
	VectorCopy( axis[ 0 ], listener.forward );
	VectorCopy( axis[ 2 ], listener.up );
}

void S_SetUnderwater( qboolean underwater )
{
	environment.underwater = underwater && s_underwater && s_underwater->integer ? 1 : 0;
}

void S_UpdateEntity( int entnum, const vec3_t origin, const vec3_t velocity, qboolean useListener )
{
	if ( entnum < 0 || entnum >= kMaxEntities ) {
		return;
	}
	Entity &e = entities[ size_t( entnum ) ];
	VectorCopy( origin, e.origin );
	if ( velocity ) {
		VectorCopy( velocity, e.velocity );
	}
	e.useListener = useListener != qfalse;
	e.known       = true;
}

void S_SetReverb( int reverbType, float reverbLevel )
{
	environment.reverbType  = reverbType >= 0 && reverbType < 26 ? reverbType : 0;
	environment.reverbLevel = std::clamp( reverbLevel, 0.0f, 1.0f );
}

void S_SetGlobalAmbientVolumeLevel( float volume )
{
	ambientLevel = std::clamp( volume, 0.0f, 1.0f );
}

void S_Update( int msec, qboolean isPaused )
{
	if ( !started || !opened ) {
		return;
	}
	clockMs += msec > 0 ? msec : 0;
	worldPaused = isPaused != qfalse;
	FollowDevice();
	if ( !opened ) {
		return;
	}

	// finished one-shots and streams
	for ( int i = 0; i < voiceCount; i++ ) {
		Voice &v = voices[ i ];
		if ( !v.submitted ) {
			continue;
		}
		if ( v.kind == VoiceKind::Sound && v.out.state == SND_VOICE_PLAYING && !v.out.looping && backend->VoiceDone( i ) ) {
			FreeVoice( v );
		} else if ( v.kind == VoiceKind::Song && v.streamEnded && backend->VoiceDone( i ) ) {
			FreeVoice( v );
		}
	}

	Music_Update();

	// loops: match this frame's requests to the voices already playing them
	for ( int i = kSongVoices; i < voiceCount; i++ ) {
		voices[ i ].matched = false;
	}
	for ( const LoopRequest &r : loopRequests ) {
		int   best = -1;
		float bestDist = 0;
		for ( int i = kSongVoices; i < voiceCount; i++ ) {
			const Voice &v = voices[ i ];
			if ( v.kind != VoiceKind::Loop || v.matched || v.sfx != r.sfx ) {
				continue;
			}
			vec3_t d;
			VectorSubtract( v.origin, r.origin, d );
			const float dist = VectorLength( d );
			if ( best < 0 || dist < bestDist ) {
				best     = i;
				bestDist = dist;
			}
		}
		if ( best < 0 ) {
			if ( r.sfx <= 0 || size_t( r.sfx ) >= sfxList.size() ) {
				continue;
			}
			Sfx &sfx = sfxList[ size_t( r.sfx ) ];
			if ( !LoadSfx( sfx ) ) {
				continue;
			}
			best = AllocVoice( true );
			if ( best < 0 ) {
				continue;
			}
			Voice &v      = voices[ best ];
			v.kind        = VoiceKind::Loop;
			v.sfx         = r.sfx;
			v.entnum      = -1;
			v.channel     = FCHAN_AUTO;
			v.fixed       = true;
			v.local       = sfx.defaults.local;
			v.ui          = false;
			v.group       = GROUP_AMBIENT;
			v.started     = clockMs;
			v.out.state   = SND_VOICE_PLAYING;
			v.out.generation++;
	v.submitted = false;
			v.out.buffer  = sfx.buffer;
			v.out.looping = 1;
			v.out.pitch   = 1;
		}
		Voice &v = voices[ best ];
		v.matched = true;
		VectorCopy( r.origin, v.origin );
		VectorCopy( r.velocity, v.out.velocity );
		v.volume      = r.volume;
		v.out.minDist = r.minDist;
	}
	for ( int i = kSongVoices; i < voiceCount; i++ ) {
		if ( voices[ i ].kind == VoiceKind::Loop && !voices[ i ].matched ) {
			StopVoiceAt( i );
		}
	}

	// streams, then every voice's state for the back end
	const bool traced = TracedOcclusion();
	int        traceBudget = kOcclusionPerFrame;
	for ( int n = 0; n < voiceCount; n++ ) {
		// round robin, so every voice gets its turn at the trace budget
		const int i = kSongVoices + ( occlusionNext - kSongVoices + n ) % std::max( 1, voiceCount - kSongVoices );
		if ( n >= voiceCount - kSongVoices ) {
			break;
		}
		Voice &v = voices[ i ];
		if ( v.kind == VoiceKind::None ) {
			v.out.state = SND_VOICE_FREE;
			continue;
		}
		if ( v.stream ) {
			FeedStream( i );
		}
		Spatialize( v );
		v.out.gain  = v.volume * GroupGain( v.group );
		v.out.state = worldPaused && !v.ui ? SND_VOICE_PAUSED : SND_VOICE_PLAYING;
		// a level-wide sound (script dialogue, the intro's narrator) is heard
		// the same everywhere, as Miles played it: traced from the listener
		// to its entity's feet, a cinematic's lines lost up to 60% to the
		// floor and furniture (BUG-008). Speech of any kind is never traced
		// either (BUG-015): townsfolk answering Julie, lines a script starts
		// with `sound`, and shopkeepers behind counters met the same tables
		// and floor edges as Angus did. Miles traced nothing.
		if ( traced && !v.out.relative && v.out.world && v.out.minDist < kLevelWideMinDist && !IsSpeech( v ) ) {
			v.out.gain *= Occlusion( v, msec, &traceBudget );
		} else {
			v.occlusion    = 1;
			v.occlusionGen = -1;
		}
	}
	occlusionNext = kSongVoices + ( occlusionNext - kSongVoices + kOcclusionPerFrame ) % std::max( 1, voiceCount - kSongVoices );
	LimitCopies();
	for ( int i = 0; i < kSongVoices; i++ ) {
		Voice &v = voices[ i ];
		if ( v.kind == VoiceKind::None ) {
			v.out.state = SND_VOICE_FREE;
			continue;
		}
		if ( v.stream ) {
			FeedStream( i );
		}
		Spatialize( v );
		v.out.gain  = v.volume * GroupGain( v.group );
		v.out.state = worldPaused && !v.ui ? SND_VOICE_PAUSED : SND_VOICE_PLAYING;
	}
	listener.gain = 1;
	sndEnvironment_t env = environment;
	if ( !s_reverb->integer ) {
		env.reverbType  = 0;
		env.reverbLevel = 0;
	}
	env.reflections = std::clamp( s_phasereflections->value, 0.0f, 1.0f );
	env.phaseReverb = std::clamp( s_phasereverb->value, 0.0f, 2.0f );
	static sndVoice_t table[ SND_MAX_VOICES ];
	for ( int i = 0; i < voiceCount; i++ ) {
		table[ i ] = voices[ i ].out;
	}
	if ( levelGeometry && backend->PlaceSubmodels ) {
		backend->PlaceSubmodels( submodelPlaces.data(), int( submodelPlaces.size() ) );
	}
	backend->Update( table, voiceCount, &listener, &env );
	for ( int i = 0; i < voiceCount; i++ ) {
		voices[ i ].submitted = voices[ i ].kind != VoiceKind::None;
	}
	RenderLoopback( msec );
}

// --- tests ------------------------------------------------------------------

int S_VoiceCount( void )
{
	return voiceCount;
}

void S_VoiceInfo( int index, sndVoiceInfo_t *out )
{
	std::memset( out, 0, sizeof( *out ) );
	if ( index < 0 || index >= voiceCount ) {
		return;
	}
	const Voice &v = voices[ index ];
	if ( v.kind == VoiceKind::None ) {
		return;
	}
	out->active = 1;
	if ( v.kind == VoiceKind::Song ) {
		Q_strncpyz( out->name, MUSIC_CurrentFile(), sizeof( out->name ) );
	} else {
		Q_strncpyz( out->name, sfxList[ size_t( v.sfx ) ].name.c_str(), sizeof( out->name ) );
	}
	out->entnum       = v.entnum;
	out->channel      = v.channel;
	out->loop         = v.kind == VoiceKind::Loop;
	out->music        = v.kind == VoiceKind::Song;
	out->paused       = v.out.state == SND_VOICE_PAUSED;
	out->gain         = v.out.gain;
	out->distanceGain = float( DistanceGain( v ) );
	out->time         = VoiceSeconds( index );
}

int S_TakeLoopback( float *out, int maxFrames )
{
	const int    channels = s_loopbackChannels && s_loopbackChannels->integer == 2 ? 2 : 1;
	const size_t have     = loopbackFrames.size() / size_t( channels );
	const size_t n        = std::min( have, size_t( std::max( 0, maxFrames ) ) );
	if ( out && n ) {
		std::memcpy( out, loopbackFrames.data(), n * size_t( channels ) * sizeof( float ) );
	}
	loopbackFrames.erase( loopbackFrames.begin(), loopbackFrames.begin() + std::ptrdiff_t( n * size_t( channels ) ) );
	return int( n );
}

void S_BackendStats( int *sources, int *buffers, int *underruns )
{
	sndBackendStats_t stats{};
	if ( opened && backend->Stats ) {
		backend->Stats( &stats );
	}
	*sources   = stats.sources;
	*buffers   = stats.buffers;
	*underruns = stats.streamUnderruns;
}

int S_BackendReadBack( int voice, float origin[ 3 ], float *gain, int *state )
{
	if ( !opened || !backend->ReadBack || voice < 0 || voice >= voiceCount ) {
		return 0;
	}
	return backend->ReadBack( voice, origin, gain, state );
}

int S_OcclusionReadBack( int voice, sndOcclusionReadBack_t *out )
{
	*out = sndOcclusionReadBack_t{};
	if ( !opened || !backend->OcclusionReadBack || voice < 0 || voice >= voiceCount ) {
		return 0;
	}
	return backend->OcclusionReadBack( voice, out );
}

void S_LoadLevelGeometry( const char *bspName )
{
	if ( !started ) {
		return;
	}
	levelGeometry.reset();
	submodelPlaces.clear();
	levelBsp = bspName ? Normalize( bspName ) : std::string();
	HandGeometry();
}

void S_FreeLevelGeometry( void )
{
	if ( !started ) {
		return;
	}
	if ( levelGeometry && opened && backend->LoadGeometry ) {
		backend->LoadGeometry( nullptr );
	}
	levelGeometry.reset();
	levelBsp.clear();
	submodelPlaces.clear();
}

void S_ClearSubmodels( void )
{
	submodelPlaces.clear();
}

void S_AddSubmodel( int submodel, int entnum, const vec3_t origin, const vec3_t angles )
{
	if ( levelBsp.empty() || submodel <= 0 ) {
		return;
	}
	sndSubmodelPlace_t p;
	p.submodel = submodel;
	p.entnum   = entnum;
	VectorCopy( origin, p.origin );
	VectorCopy( angles, p.angles );
	submodelPlaces.push_back( p );
}

int S_CoreVoiceState( int voice, float origin[ 3 ], float *gain, float *distanceGain, int *state, int *relative )
{
	if ( voice < 0 || voice >= voiceCount || voices[ voice ].kind == VoiceKind::None ) {
		return 0;
	}
	const Voice &v = voices[ voice ];
	VectorCopy( v.out.origin, origin );
	*gain         = v.out.gain;
	*distanceGain = float( DistanceGain( v ) );
	*state        = v.out.state;
	*relative     = v.out.relative;
	return 1;
}

void S_SpatialState( int *hrtf, int *headTracking )
{
	sndBackendStats_t stats{};
	if ( opened && backend->Stats ) {
		backend->Stats( &stats );
	}
	*hrtf         = stats.hrtf;
	*headTracking = stats.headTracking;
}

const char *S_BackendName( void )
{
	return opened ? backend->name : "none";
}

} // extern "C"
