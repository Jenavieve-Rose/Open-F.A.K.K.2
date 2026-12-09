// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - the sound core's shared state (phase 7): snd_main.cpp
// (sounds, voices, the listener) and snd_music.cpp (the soundtrack).
#pragma once

#include "snd_backend.h"
#include "snd_public.h"

#include "../qcommon/qcommon.h"

#include "fakk/audio.h"
#include "fakk/script.h"

#include <memory>
#include <string>
#include <vector>

namespace snd {

// FAKK2's entity channels (Ritual's q_shared.h, game/shared). The engine's
// q_shared.h keeps openmohaa's CHAN_ order, which differs.
enum Channel {
	FCHAN_AUTO,
	FCHAN_LOCAL,
	FCHAN_WEAPON,
	FCHAN_VOICE,
	FCHAN_ITEM,
	FCHAN_BODY,
	FCHAN_DIALOG,
	FCHAN_DIALOG_SECONDARY,
	FCHAN_WEAPONIDLE,
	FCHAN_MENU,
	FCHAN_COUNT
};

// What global/sound0.txt says about one sound.
struct SoundDefaults {
	float volume    = -1; // -1: the file's global default
	float minDist   = -1;
	bool  local     = false;
	int   loopStart = -1; // frames
	int   loopEnd   = -1;
	int   maxNumber = 0;  // 0: no limit
	float maxFactor = 0;  // 0: no limit; else the copies together are at most the loudest times this
	float boost     = 1;  // the port's own gain on top of the volume (BUG-008)
};

struct Sfx {
	std::string   name; // lower case, '/' separators
	SoundDefaults defaults;
	bool          loaded   = false;
	bool          failed   = false;
	int           buffer   = -1;
	int           rate     = 0;
	int           channels = 0;
	size_t        frames   = 0;
	int64_t       cueStart = -1; // a WAV cue chunk's loop start
	int           sequence = 0;  // registration sequence that last asked for it
};

enum class VoiceKind { None, Sound, Loop, Song };

// A voice as the core keeps it; `out` is what the back end is given.
struct Voice {
	VoiceKind kind     = VoiceKind::None;
	int       sfx      = 0;
	int       entnum   = -1;
	int       channel  = 0;
	bool      fixed    = false; // origin given at the start, not the entity's
	vec3_t    origin   = {0, 0, 0};
	bool      local    = false; // 2D, at the listener
	bool      ui       = false; // the interface's: never paused
	float     volume   = 1;     // the game's volume for the sound
	int       group    = 0;     // Group
	int64_t   started  = 0;     // core clock, ms
	bool      matched  = false; // loops: asked for again this frame
	bool      submitted = false; // the back end has been given this sound
	// streams (the music's songs)
	std::unique_ptr<fakk::SoundStream> stream;
	bool      streamLoop  = false;
	bool      streamEnded = false; // the decoder ran out (and does not loop)
	uint64_t  streamQueuedFrames = 0;
	// occlusion (chunk 7.14): the gain factor walls give, eased toward its target
	float     occlusion       = 1;
	float     occlusionTarget = 1;
	int       occlusionGen    = -1; // out.generation it was worked out for
	sndVoice_t out{};
};

enum Group { GROUP_EFFECTS, GROUP_AMBIENT, GROUP_DIALOG, GROUP_MENU, GROUP_MUSIC };

constexpr int kSongVoices = 2; // voices 0 and 1: the music's cross-fade pair

// --- snd_main.cpp, for snd_music.cpp --------------------------------------
int64_t Now();                       // the core clock, ms of S_Update time
Voice  &VoiceAt(int index);
bool    BackendReady();
// Starts a stream on a song voice; false if the file cannot be read.
bool    StartSongVoice(int index, const std::string &file, bool loop, double startSeconds, float gain);
void    StopVoice(int index);
double  VoiceSeconds(int index);     // seconds into its sound
bool    VoiceFinished(int index);
float   CvarMusicVolume();

// --- snd_music.cpp ----------------------------------------------------------
void Music_Init();
void Music_Shutdown();
void Music_Update();
void Music_StopAll();         // saves positions, as stopping a song does
void Music_Restarted();       // after snd_restart: songs start again

} // namespace snd
