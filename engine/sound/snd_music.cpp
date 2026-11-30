// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - the dynamic music (chunk 7.2).
//
// A level names a soundtrack (CS_SOUNDTRACK, a .mus file: see
// engine/formats/include/fakk/audio.h); the game sets the player's music mood
// and fallback mood and the music's volume (playerState_t), and the client
// game passes them on (MUSIC_UpdateMood, MUSIC_UpdateVolume). The rules are
// those of the retail engine, as openmohaa keeps them from the same Ritual
// code (snd_openal_new.cpp):
//
//  - A soundtrack with no mood set starts at normal/normal.
//  - When the mood changes and the soundtrack has a song of that name, that
//    song plays. The song playing fades out over the new song's fadetime
//    while the new one fades in, on the other voice of the pair; an
//    `interrupt` song (fadetime 0, restart) cuts the old one off.
//  - A song that ends (one without `loop`) hands over to the fallback mood.
//  - A stopped song remembers where it was and resumes there next time,
//    unless it is marked `restart`.
//  - Going back from action to the mood before it skips an `interrupt` song
//    for the fallback (the retail "restoring music from action state").
//  - Mood none stops the music; soundtrack "none" or "" too.
//  - Each song's volume is its `volume` times the game's music volume (with
//    its fade time) times s_musicvolume.
//
// openmohaa's fades compute the fade-out gain rising instead of falling; the
// fades here are plain linear ramps over the song's fadetime.
#include "snd_local.h"

#include <algorithm>
#include <cstring>

namespace snd {
namespace {

enum class Fade { None, In, Out };

struct Song {
	fakk::MusicSong def;
	int             mood     = -1;
	double          position = 0; // seconds, where it stopped
};

struct SongVoice {
	int     song      = -1;
	Fade    fade      = Fade::None;
	int64_t fadeStart = 0;
	float   fadeTime  = 0; // seconds
};

std::string       soundtrack;
std::vector<Song> songs;
bool              active  = false;
bool              loaded  = false;
int               current = -1; // the song most recently started
int               currentMood  = mood_none;
int               fallbackMood = mood_none;
SongVoice         pair[ kSongVoices ];

// the game's music volume and its fade
float   gameVolume     = 1;
float   gameVolumeFrom = 1;
float   gameVolumeTo   = 1;
float   gameVolumeFade = 0;
int64_t gameVolumeStart = 0;

int FindSong( const char *mood )
{
	for ( size_t i = 0; i < songs.size(); i++ ) {
		if ( !Q_stricmp( songs[ i ].def.mood.c_str(), mood ) ) {
			return int( i );
		}
	}
	return -1;
}

bool SongPlaying( int v )
{
	return VoiceAt( v ).kind == VoiceKind::Song && pair[ v ].song >= 0;
}

int CurrentSongVoice()
{
	int found = -1;
	for ( int v = 0; v < kSongVoices; v++ ) {
		if ( SongPlaying( v ) && pair[ v ].song == current ) {
			found = v;
		}
	}
	return found;
}

void StopSongVoice( int v )
{
	if ( pair[ v ].song >= 0 && size_t( pair[ v ].song ) < songs.size() ) {
		Song &song   = songs[ size_t( pair[ v ].song ) ];
		const bool restart = song.def.restart || song.def.interrupt;
		song.position = restart || !SongPlaying( v ) ? 0 : VoiceSeconds( v );
	}
	StopVoice( v );
	pair[ v ] = SongVoice{};
}

bool LoadSoundtrack( const std::string &name )
{
	songs.clear();
	current = -1;
	loaded  = true;
	std::string path = name;
	if ( path.find( '.' ) == std::string::npos ) {
		path += ".mus";
	}
	void      *data = nullptr;
	const long size = FS_ReadFileEx( path.c_str(), &data, qtrue );
	if ( size <= 0 || !data ) {
		if ( data ) {
			FS_FreeFile( data );
		}
		Com_DPrintf( "MUSIC: couldn't load %s\n", path.c_str() );
		return false;
	}
	const std::string text( static_cast<const char *>( data ), size_t( size ) );
	FS_FreeFile( data );
	fakk::Soundtrack track;
	std::string      error;
	const bool       ok = fakk::ParseSoundtrack( path, text, track, &error );
	for ( const fakk::AudioProblem &p : track.unknown ) {
		Com_Printf( "MUSIC_LoadSoundtrackFile: %s in %s (line %d)\n", p.message.c_str(), path.c_str(), p.line );
	}
	if ( !ok ) {
		Com_Printf( "MUSIC_LoadSoundtrackFile: could not load %s: %s\n", path.c_str(), error.c_str() );
		return false;
	}
	for ( int v = 0; v < kSongVoices; v++ ) {
		StopVoice( v );
		pair[ v ] = SongVoice{};
	}
	for ( const fakk::MusicSong &def : track.songs ) {
		Song song;
		song.def = def;
		if ( song.def.interrupt ) {
			song.def.fadeTime = 0;
			song.def.restart  = true;
		}
		song.mood = MusicMood_NameToNum( def.mood.c_str() );
		songs.push_back( song );
	}
	Com_DPrintf( "SOUNDTRACK: loaded %s, %d songs\n", path.c_str(), int( songs.size() ) );
	if ( currentMood == mood_none ) {
		MUSIC_UpdateMood( mood_normal, mood_normal );
	}
	return true;
}

float SongGain( int v, int64_t now )
{
	const SongVoice &p    = pair[ v ];
	const Song      &song = songs[ size_t( p.song ) ];
	float            fade = 1;
	if ( p.fade != Fade::None ) {
		const float t = p.fadeTime > 0 ? float( now - p.fadeStart ) / ( p.fadeTime * 1000.0f ) : 1.0f;
		fade = std::clamp( p.fade == Fade::In ? t : 1.0f - t, 0.0f, 1.0f );
	}
	return song.def.volume * gameVolume * fade;
}

bool PlaySong( int index )
{
	Song &song = songs[ size_t( index ) ];
	if ( CurrentSongVoice() >= 0 && index == current ) {
		return true;
	}
	const int playing = CurrentSongVoice();
	current = index;
	bool fading = false;
	if ( playing >= 0 ) {
		if ( song.def.interrupt || song.def.fadeTime <= 0 ) {
			StopSongVoice( playing );
		} else {
			pair[ playing ].fade      = Fade::Out;
			pair[ playing ].fadeTime  = song.def.fadeTime;
			pair[ playing ].fadeStart = Now();
			fading                    = true;
		}
	}
	const int v = fading && playing == 0 ? 1 : 0;
	if ( SongPlaying( v ) ) {
		StopSongVoice( v );
	}
	const double start = song.def.restart ? 0 : song.position;
	if ( !StartSongVoice( v, song.def.file, song.def.loop, start, 0 ) ) {
		Com_DPrintf( "MUSIC: could not start '%s'\n", song.def.file.c_str() );
		return false;
	}
	pair[ v ].song = index;
	if ( fading ) {
		pair[ v ].fade      = Fade::In;
		pair[ v ].fadeTime  = song.def.fadeTime;
		pair[ v ].fadeStart = Now();
	}
	VoiceAt( v ).volume = SongGain( v, Now() );
	Com_DPrintf( "MUSIC: playing %s (%s)\n", song.def.mood.c_str(), song.def.file.c_str() );
	return true;
}

} // namespace

void Music_Init()
{
	soundtrack.clear();
	songs.clear();
	active = loaded = false;
	current      = -1;
	currentMood  = fallbackMood = mood_none;
	gameVolume   = gameVolumeFrom = gameVolumeTo = 1;
	gameVolumeFade = 0;
	for ( SongVoice &p : pair ) {
		p = SongVoice{};
	}
}

void Music_Shutdown()
{
	Music_StopAll();
	Music_Init();
}

void Music_StopAll()
{
	for ( int v = 0; v < kSongVoices; v++ ) {
		StopSongVoice( v );
	}
	current = -1;
}

void Music_Restarted()
{
	// the song voices went with the back end; Music_Update starts the
	// current mood's song again where it stopped
	for ( SongVoice &p : pair ) {
		p = SongVoice{};
	}
	current = -1;
}

void Music_Update()
{
	if ( !BackendReady() || !active ) {
		return;
	}
	const int64_t now = Now();
	// songs that ended hand over to the fallback mood
	for ( int v = 0; v < kSongVoices; v++ ) {
		if ( pair[ v ].song >= 0 && VoiceFinished( v ) ) {
			const bool wasCurrent = pair[ v ].song == current;
			songs[ size_t( pair[ v ].song ) ].position = 0;
			pair[ v ] = SongVoice{};
			if ( wasCurrent ) {
				Com_DPrintf( "MUSIC: song ended, changing from [ %s ] to [ %s ]\n", MusicMood_NumToName( currentMood ),
				             MusicMood_NumToName( fallbackMood ) );
				currentMood = fallbackMood;
				current     = -1;
			}
		}
	}
	if ( !loaded && !soundtrack.empty() ) {
		LoadSoundtrack( soundtrack );
	}
	const int playingMood = current >= 0 && CurrentSongVoice() >= 0 ? songs[ size_t( current ) ].mood : -1;
	if ( currentMood == mood_none ) {
		Music_StopAll();
	} else if ( currentMood != playingMood ) {
		const int index = FindSong( MusicMood_NumToName( currentMood ) );
		if ( index >= 0 ) {
			PlaySong( index );
		}
	}
	// the game's volume fade
	if ( gameVolume != gameVolumeTo ) {
		if ( gameVolumeFade > 0 ) {
			const float t = std::clamp( float( now - gameVolumeStart ) / ( gameVolumeFade * 1000.0f ), 0.0f, 1.0f );
			gameVolume    = gameVolumeFrom + ( gameVolumeTo - gameVolumeFrom ) * t;
		} else {
			gameVolume = gameVolumeTo;
		}
	}
	for ( int v = 0; v < kSongVoices; v++ ) {
		if ( !SongPlaying( v ) ) {
			continue;
		}
		SongVoice &p = pair[ v ];
		if ( p.fade != Fade::None && p.fadeTime > 0 && now - p.fadeStart >= int64_t( p.fadeTime * 1000.0f ) ) {
			if ( p.fade == Fade::Out ) {
				StopSongVoice( v );
				continue;
			}
			p.fade = Fade::None;
		}
		VoiceAt( v ).volume = SongGain( v, now );
	}
}

} // namespace snd

using namespace snd;

extern "C" {

void MUSIC_NewSoundtrack( const char *name )
{
	const std::string next = name ? name : "";
	if ( !Q_stricmp( next.c_str(), soundtrack.c_str() ) ) {
		return;
	}
	soundtrack = next;
	if ( !Q_stricmp( soundtrack.c_str(), "none" ) || soundtrack.empty() ) {
		active = false;
		Music_StopAll();
		songs.clear();
		loaded = true;
		return;
	}
	active = true;
	loaded = false;
	if ( BackendReady() ) {
		LoadSoundtrack( soundtrack );
	}
}

void MUSIC_UpdateMood( int newCurrent, int newFallback )
{
	static int lastCurrent  = -1;
	static int lastFallback = -1;
	static int seenCurrent  = -1;
	static int seenFallback = -1;
	if ( newCurrent == seenCurrent && newFallback == seenFallback ) {
		return;
	}
	const bool wasAction = newCurrent == lastCurrent && newFallback == lastFallback && seenCurrent == mood_action;
	lastCurrent  = seenCurrent;
	lastFallback = seenFallback;
	seenCurrent  = newCurrent;
	seenFallback = newFallback;
	currentMood  = newCurrent;
	fallbackMood = newFallback;
	active       = active || !soundtrack.empty();
	Com_DPrintf( "MUSIC: changing from [ %s | %s ] to [ %s | %s ]\n", MusicMood_NumToName( lastCurrent ),
	             MusicMood_NumToName( lastFallback ), MusicMood_NumToName( newCurrent ),
	             MusicMood_NumToName( newFallback ) );
	if ( wasAction ) {
		const int index = FindSong( MusicMood_NumToName( newCurrent ) );
		if ( index >= 0 && songs[ size_t( index ) ].def.interrupt ) {
			Com_DPrintf( "MUSIC: restoring music from action state, skipping [ %s ] for [ %s ]\n",
			             MusicMood_NumToName( newCurrent ), MusicMood_NumToName( newFallback ) );
			currentMood = fallbackMood;
		}
	}
}

void MUSIC_UpdateVolume( float volume, float fadeTime )
{
	if ( gameVolumeTo == volume && gameVolumeFade == fadeTime ) {
		return;
	}
	gameVolumeFrom  = gameVolume;
	gameVolumeTo    = volume;
	gameVolumeFade  = fadeTime;
	gameVolumeStart = Now();
}

const char *MUSIC_CurrentMood( void )
{
	const int v = CurrentSongVoice();
	return v >= 0 ? songs[ size_t( current ) ].def.mood.c_str() : "";
}

const char *MUSIC_CurrentFile( void )
{
	const int v = CurrentSongVoice();
	return v >= 0 ? songs[ size_t( current ) ].def.file.c_str() : "";
}

float MUSIC_CurrentGain( void )
{
	const int v = CurrentSongVoice();
	return v >= 0 ? VoiceAt( v ).volume : 0;
}

void MUSIC_SeekNearEnd( float seconds )
{
	const int v = CurrentSongVoice();
	if ( v < 0 ) {
		return;
	}
	Voice &voice = VoiceAt( v );
	if ( !voice.stream ) {
		return;
	}
	// restart the stream near its end: what is queued is dropped
	const uint64_t frames = voice.stream->frames();
	const uint64_t back   = uint64_t( seconds * float( voice.stream->rate() ) );
	const double   at     = double( frames > back ? frames - back : 0 ) / voice.stream->rate();
	const Song    &song   = songs[ size_t( current ) ];
	const float    gain   = voice.volume;
	StartSongVoice( v, song.def.file, song.def.loop, at, gain );
}

} // extern "C"
