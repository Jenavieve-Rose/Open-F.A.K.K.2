// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - sounds, soundtracks, lip-sync data and sound alias lists (chunk 2.8).
//
// Sounds. The retail data holds two kinds of sound file:
//   .wav  RIFF/WAVE, Microsoft PCM (format 1), 8- or 16-bit, mono or stereo,
//         11025, 22050 or 44100 Hz. The retail loader accepted PCM only
//         ("Microsoft PCM format only" in fakk2.exe). A `cue ` chunk gives the
//         loop start, as in Quake III.
//   .mp3  MPEG-1/2 layer III, either a bare stream or wrapped in RIFF/WAVE
//         with format 0x55 (880 of the 1,396 retail files). Decoded with
//         minimp3 (vendor/minimp3, CC0).
// Both decode to interleaved signed 16-bit samples.
//
// Soundtracks (.mus): the format MUSIC_LoadSoundtrackFile read (strings in
// fakk2.exe; the same loader survives in openmohaa's snd_openal_new.cpp):
//   path <directory>
//   <mood> <file>             a song; the mood name is its alias
//   !<mood> <command> [args]  volume v, fadetime t, loop, restart, interrupt
// Comments are //. Unknown commands and commands for songs not yet defined
// were printed and skipped; they are reported here.
//
// Lip-sync data (.lip): text written by Ritual's lipsync tool. The first
// value is the length of the sound in seconds, then one mouth amplitude per
// sample, about 20 to 25 per second.
//
// Sound manager files (maps/<map>.snd): level scripts written by the game's
// sound manager (SoundManager::Save, fgame/soundman.cpp in Ritual's SDK):
// `spawn <class> key value ...` lines and a closing `end`.
//
// Sound aliases: `alias` and `aliascache` lines in TIKI init blocks and
// level scripts, `alias <name> <file> [parameters]`. Parameters, from
// fakk2.exe: weight <f>, maxuse <n>, timeout <f>, stop, global.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace fakk {

constexpr size_t   kSoundMaxBytes    = 32u * 1024u * 1024u; // largest retail sound is under 6 MB
constexpr uint32_t kSoundMinRate     = 8000;
constexpr uint32_t kSoundMaxRate     = 48000;
constexpr uint16_t kSoundMaxChannels = 2;
constexpr size_t   kSoundMaxFrames   = size_t{kSoundMaxRate} * 60u * 15u; // 15 minutes
constexpr size_t   kSoundMaxChunks   = 256;                               // RIFF chunks walked

struct Sound {
    uint32_t             rate       = 0;
    uint16_t             channels   = 0;
    uint16_t             sourceBits = 0;  // 8 or 16 for PCM; 0 for MP3
    bool                 mp3        = false;
    int64_t              loopStart  = -1; // frame, from a `cue ` chunk; -1 for none
    uint32_t             factFrames = 0;  // frames a `fact` chunk declares; 0 for none
    std::vector<int16_t> samples;         // interleaved

    size_t frames() const { return channels ? samples.size() / channels : 0; }
    double seconds() const { return rate ? static_cast<double>(frames()) / rate : 0.0; }
};

// RIFF/WAVE holding PCM or MPEG layer III.
bool DecodeWav(const uint8_t *data, size_t size, Sound &out, std::string *error);
// A bare MPEG layer III stream (leading padding and ID3 tags are skipped).
bool DecodeMp3Stream(const uint8_t *data, size_t size, Sound &out, std::string *error);
// Either of the above, chosen by the RIFF magic: what the engine sees for
// both .wav and .mp3 names.
bool DecodeSound(const uint8_t *data, size_t size, Sound &out, std::string *error);

struct AudioProblem {
    std::string file;
    int32_t     line = 0;
    std::string message;
};

constexpr size_t kTextMaxBytes  = 1u << 20;
constexpr size_t kMusicMaxSongs = 16; // MAX_MUSIC_SONGS

struct MusicSong {
    std::string mood;     // as written
    std::string file;     // path + file
    float       volume    = 1;
    float       fadeTime  = 1;
    bool        loop      = false;
    bool        restart   = false;
    bool        interrupt = false;
    int32_t     line      = 0;
};

struct Soundtrack {
    std::string               path;
    std::vector<MusicSong>    songs;
    std::vector<AudioProblem> unknown; // lines the retail loader printed and skipped
};

bool ParseSoundtrack(const std::string &name, const std::string &text, Soundtrack &out, std::string *error);

constexpr size_t kLipMaxSamples = 65536;
constexpr float  kLipMaxSeconds = 600;

struct LipSync {
    float                 seconds = 0;
    std::vector<uint16_t> levels;

    float rate() const { return seconds > 0 ? static_cast<float>(levels.size()) / seconds : 0; }
};

bool ParseLipSync(const std::string &text, LipSync &out, std::string *error);

constexpr size_t kSoundManagerMaxEntities = 4096;
constexpr size_t kSoundManagerMaxKeys     = 64;

struct SoundEntity {
    std::string                                      className;
    std::vector<std::pair<std::string, std::string>> keys;
    int32_t                                          line = 0;

    const std::string *value(const std::string &key) const;
};

struct SoundManagerFile {
    std::vector<SoundEntity>  entities;
    std::vector<AudioProblem> unknown; // classes the sound manager does not write
};

// TriggerSpeaker, RandomSpeaker, TriggerMusic and TriggerReverb are the
// classes the sound manager saves. A file must end with `end`.
bool ParseSoundManagerFile(const std::string &name, const std::string &text, SoundManagerFile &out, std::string *error);

struct SoundAlias {
    std::string name;
    std::string file;
    float       weight  = 1;
    int32_t     maxUse  = -1; // unlimited
    float       timeout = 0;
    bool        stop    = false;
    bool        global  = false;
    std::vector<std::string> problems; // what the retail engine printed; the alias was kept
};

// args: {"alias" or "aliascache", name, file, parameters...}. Fails only
// without a name and file. An unknown parameter or a missing or out-of-range
// value is recorded in out.problems with the message the retail engine
// printed, and the parameter keeps its default, as it did there.
bool ParseAlias(const std::vector<std::string> &args, SoundAlias &out, std::string *error);

// One alias list (a model's, or the global one). Lookup is case-blind. A
// name picks among the aliases named exactly so or so plus digits
// ("snd_idle" -> snd_idle1, snd_idle2, ...), weighted by `weight`.
struct AliasList {
    std::vector<SoundAlias>  aliases;
    std::vector<std::string> duplicates; // a second alias of one name with another file

    void add(const SoundAlias &alias);
    std::vector<const SoundAlias *> candidates(const std::string &name) const;
    // `roll` in [0, 1). Returns nullptr when nothing matches.
    const SoundAlias *pick(const std::string &name, float roll) const;
};

} // namespace fakk
