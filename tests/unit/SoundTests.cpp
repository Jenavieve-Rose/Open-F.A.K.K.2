// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - suite T7: the sound system (phase 7).
//
// The tests start the engine's file system on the retail data and drive the
// sound core (engine/sound) directly, through OpenAL Soft's loopback device:
// every S_Update(ms) renders exactly that much sound, so a scene is the same
// samples on every run. The loopback renders mono float at 22,050 Hz, the
// rate of the sounds the scenes use, so nothing is resampled.
//
// OpenAL Soft must be installed (Homebrew's openal-soft, or
// FAKK2_OPENAL_LIBRARY); the tests skip without it or without the retail data.

#include "EngineSupport.h"
#include "TestSupport.h"

#include "../../engine/sound/snd_public.h"
#include "fakk/audio.h"
#include "fakk/gamedata.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <thread>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace fc {
float SoundLength(const char *path);
byte *SoundAmplitudes(const char *name, int *number_of_amplitudes);
} // namespace fc

namespace {

constexpr int kRate   = 22050;
constexpr int kStepMs = 20; // 441 frames
constexpr int kStep   = kRate * kStepMs / 1000;

// FAKK2's channels (game/shared/q_shared.h)
enum { CHAN_AUTO_, CHAN_LOCAL_, CHAN_WEAPON_, CHAN_VOICE_, CHAN_ITEM_, CHAN_BODY_, CHAN_DIALOG_, CHAN_DIALOG2_,
       CHAN_WEAPONIDLE_, CHAN_MENU_ };

struct Rig {
    std::string data;
    bool        up     = false;
    bool        inited = false;

    // Starts the file system and the sound system; loopback unless told not to.
    bool start(bool loopback = true, const char *backend = "openal")
    {
        data = fakktest::RetailDataDirectory();
        if (data.empty()) {
            return false;
        }
        if (!enginetest::FilesystemUp(data, enginetest::MakeTempDirectory("t7-home"))) {
            return false;
        }
        Cvar_Set2("s_initsound", "1", qtrue);
        Cvar_Set2("s_backend", backend, qtrue);
        Cvar_Set2("s_loopback", loopback ? "1" : "0", qtrue);
        Cvar_Set2("s_loopbackRate", std::to_string(kRate).c_str(), qtrue);
        Cvar_Set2("s_loopbackChannels", "1", qtrue);
        Cvar_Set2("s_loopbackKeep", "4000", qtrue);
        Cvar_Set2("s_volume", "1", qtrue);
        Cvar_Set2("s_musicvolume", "1", qtrue);
        Cvar_Set2("s_dialogvolume", "1", qtrue);
        Cvar_Set2("s_ambientvolume", "1", qtrue);
        Cvar_Set2("s_reverb", "0", qtrue);
        Cvar_Set2("s_voices", "96", qtrue);
        S_Init();
        inited = true;
        up = S_Started() != qfalse && !Q_stricmp(S_BackendName(), backend);
        if (up) {
            S_BeginRegistration();
            listen({0, 0, 0});
        }
        return up;
    }

    ~Rig()
    {
        if (inited) {
            S_Shutdown();
        }
    }

    // Real time, for back ends that play only to a device (PHASE).
    void runRealTime(int ms, bool isPaused = false)
    {
        for (int t = 0; t < ms; t += kStepMs) {
            S_Update(kStepMs, isPaused ? qtrue : qfalse);
            std::this_thread::sleep_for(std::chrono::milliseconds(kStepMs));
        }
    }

    // The listener: entity 0 at `at`, facing +x, z up.
    void listen(const std::vector<float> &at)
    {
        vec3_t origin = {at[0], at[1], at[2]};
        vec3_t axis[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        S_Respatialize(0, origin, axis);
    }

    // Runs ms of sound in 20 ms frames; the rendered frames are appended.
    void run(int ms, std::vector<float> *out = nullptr, bool isPaused = false)
    {
        for (int t = 0; t < ms; t += kStepMs) {
            S_Update(kStepMs, isPaused ? qtrue : qfalse);
        }
        take(out);
    }

    void take(std::vector<float> *out)
    {
        std::vector<float> buffer(static_cast<size_t>(kRate));
        for (int n; (n = S_TakeLoopback(buffer.data(), int(buffer.size()))) > 0;) {
            if (out) {
                out->insert(out->end(), buffer.begin(), buffer.begin() + n);
            }
        }
    }
};

#define T7_REQUIRE_SOUND(rig, ...)                                                                                \
    Rig rig;                                                                                                      \
    if (fakktest::RetailDataDirectory().empty()) {                                                                \
        XCTSkip("Retail game data not found. Set FAKK2_DATA_DIR to the \"fakk\" folder.");                        \
    }                                                                                                             \
    if (!rig.start(__VA_ARGS__)) {                                                                                \
        XCTSkip("OpenAL Soft did not start (install openal-soft or set FAKK2_OPENAL_LIBRARY)");                   \
    }

// A sound decoded as the core decodes it, as floats.
std::vector<float> Samples(const std::string &name)
{
    std::string bytes;
    if (!enginetest::ReadEngineFile(name, &bytes)) {
        return {};
    }
    fakk::Sound sound;
    std::string error;
    if (!fakk::DecodeSound(reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size(), sound, &error)) {
        return {};
    }
    std::vector<float> out(sound.samples.size());
    for (size_t i = 0; i < out.size(); i++) {
        out[i] = sound.samples[i] / 32768.0f;
    }
    return out;
}

double Dot(const std::vector<float> &a, const std::vector<float> &b, size_t from = 0, size_t to = SIZE_MAX)
{
    double sum = 0;
    to         = std::min({to, a.size(), b.size()});
    for (size_t i = from; i < to; i++) {
        sum += double(a[i]) * b[i];
    }
    return sum;
}

double Rms(const std::vector<float> &a)
{
    return a.empty() ? 0 : std::sqrt(Dot(a, a) / double(a.size()));
}

// The sounds the scenes use: retail, 22,050 Hz mono 16-bit, no loop points,
// no cue, no entry in sound0.txt. Those the scene lets end on their own end
// near zero: OpenAL Soft fades out a sound cut off mid-wave (rumble.wav ends
// at -0.32), which is right but not what a plain reference mixer does.
const char *kRumble  = "sound/environment/ambiences/rumble.wav";
const char *kQuake   = "sound/environment/ambiences/earthquake.wav";
const char *kVolcano = "sound/misc/volc2.wav";
const char *kPulse   = "sound/environment/ambiences/lowpulse.wav";
const char *kShot    = "sound/weapons/shotgun/shotfire.wav";
const char *kPortal  = "sound/misc/portal.wav";
const char *kDoor    = "sound/doors/mechanical/lrgslow2.wav";
const char *kBlast   = "sound/impact/explosion/big2b.wav";

// OpenAL Soft's gain from a mono source to a mono output, found by playing a
// sound at the listener alone: the scale the reference mixer uses.
double MonoGain(Rig &rig)
{
    const std::vector<float> ref = Samples(kRumble);
    const sfxHandle_t        sfx = S_RegisterSound(kRumble);
    S_StartSound(nullptr, 0, CHAN_AUTO_, sfx, 1.0f, 100.0f);
    std::vector<float> out;
    rig.run(1000, &out);
    S_StopAllSounds();
    rig.run(100);
    return Dot(out, ref) / Dot(ref, ref, 0, out.size());
}

} // namespace

// --- T7.1 ---------------------------------------------------------------------

FAKK_TEST(SoundTests, testOpensTheLoopbackDeviceWithoutHardware)
{
    T7_REQUIRE_SOUND(rig);
    XCTAssertEqual(std::string(S_BackendName()), std::string("openal"));
    // nothing playing: silence, and exactly the frames asked for
    std::vector<float> out;
    rig.run(1000, &out);
    XCTAssertEqual(out.size(), size_t(kRate));
    XCTAssertEqual(Rms(out), 0.0);
    // a sound at the listener comes out
    S_StartSound(nullptr, 0, CHAN_AUTO_, S_RegisterSound(kRumble), 1.0f, 100.0f);
    out.clear();
    rig.run(500, &out);
    XCTAssertGreaterThan(Rms(out), 0.1);
}

FAKK_TEST(SoundTests, testOpensTheDefaultOutput)
{
    T7_REQUIRE_SOUND(rig, false);
    XCTAssertEqual(std::string(S_BackendName()), std::string("openal"));
    S_StartSound(nullptr, 0, CHAN_AUTO_, S_RegisterSound(kShot), 0.05f, 100.0f);
    rig.run(200);
    int sources = 0, buffers = 0, underruns = 0;
    S_BackendStats(&sources, &buffers, &underruns);
    XCTAssertGreaterThanOrEqual(sources, 1);
    XCTAssertGreaterThanOrEqual(buffers, 1);
}

// --- T7.2 ---------------------------------------------------------------------

namespace {

// The reference mixer: the channel model and the attenuation curve written
// out plainly, frame step by frame step, as the core's documentation says
// they behave (engine/sound/snd_main.cpp).
struct RefVoice {
    const std::vector<float> *samples;
    size_t pos     = 0;
    int    entnum  = -1;
    int    channel = 0;
    bool   loop    = false;
    bool   ui      = false;
    double volume  = 1;
    double minDist = 1;
    bool   relative = false;
    float  origin[3] = {0, 0, 0};
    bool   follows = false;
};

struct RefMixer {
    std::vector<RefVoice> voices;
    std::map<int, std::vector<float>> entityAt;
    double master = 1, monoGain = 1;
    std::vector<float> out;

    void start(const std::vector<float> &s, const float *origin, int entnum, int channel, double volume, double minDist,
               bool relative, bool ui = false)
    {
        if (channel != CHAN_AUTO_) {
            stop(entnum, channel);
        }
        RefVoice v;
        v.samples  = &s;
        v.entnum   = entnum;
        v.channel  = channel;
        v.volume   = volume;
        v.minDist  = minDist;
        v.relative = relative;
        v.ui       = ui;
        v.follows  = origin == nullptr;
        if (origin) {
            std::copy(origin, origin + 3, v.origin);
        }
        voices.push_back(v);
    }
    void stop(int entnum, int channel)
    {
        voices.erase(std::remove_if(voices.begin(), voices.end(),
                                    [&](const RefVoice &v) { return !v.loop && v.entnum == entnum && v.channel == channel; }),
                     voices.end());
    }
    void step(bool isPaused)
    {
        const size_t at = out.size();
        out.resize(at + kStep, 0.0f);
        for (RefVoice &v : voices) {
            if (isPaused && !v.ui) {
                continue;
            }
            const float *p = v.origin;
            if (v.follows && entityAt.count(v.entnum)) {
                p = entityAt[v.entnum].data();
            }
            const double d    = std::sqrt(double(p[0]) * p[0] + double(p[1]) * p[1] + double(p[2]) * p[2]);
            const double dist = v.relative ? 1.0 : (d <= v.minDist ? 1.0 : v.minDist / d);
            const double gain = v.volume * master * dist * monoGain;
            for (int i = 0; i < kStep; i++) {
                if (v.pos >= v.samples->size()) {
                    if (!v.loop) {
                        break;
                    }
                    v.pos = 0;
                }
                out[at + size_t(i)] += float((*v.samples)[v.pos++] * gain);
            }
        }
        voices.erase(std::remove_if(voices.begin(), voices.end(),
                                    [](const RefVoice &v) { return !v.loop && v.pos >= v.samples->size(); }),
                     voices.end());
    }
};

} // namespace

namespace {

// The T7.2 scene: ten seconds of the channel model at work. step(ms) plays
// what the script holds at that moment, mirrors it into the reference mixer
// when there is one, and says whether the world is paused.
struct Scene {
    std::vector<float> blast = Samples(kBlast), quake = Samples(kQuake), volcano = Samples(kVolcano),
                       pulse = Samples(kPulse), shot = Samples(kShot), portal = Samples(kPortal), door = Samples(kDoor);
    sfxHandle_t sBlast = S_RegisterSound(kBlast), sQuake = S_RegisterSound(kQuake), sVolcano = S_RegisterSound(kVolcano),
                sPulse = S_RegisterSound(kPulse), sShot = S_RegisterSound(kShot), sPortal = S_RegisterSound(kPortal);
    const float at200[3]  = {200, 0, 0};   // twice minDist 100: half volume
    const float at50[3]   = {0, 50, 0};    // inside minDist: full volume
    const float atShot[3] = {-300, -300, 0};

    bool ok() const
    {
        return !(blast.empty() || quake.empty() || volcano.empty() || pulse.empty() || shot.empty() || portal.empty()
                 || door.empty());
    }

    bool step(int ms, RefMixer *ref)
    {
        const bool isPaused = ms >= 8000 && ms < 8500;
        if (ms == 0) { // a sound at the listener
            S_StartSound(nullptr, 0, CHAN_AUTO_, sBlast, 0.8f, 100);
            if (ref) ref->start(blast, nullptr, 0, CHAN_AUTO_, 0.8, 100, true);
        }
        if (ms == 500) { // entity 5's weapon channel, 200 units away
            S_StartSound(at200, 5, CHAN_WEAPON_, sQuake, 1.0f, 100);
            if (ref) ref->start(quake, at200, 5, CHAN_WEAPON_, 1.0, 100, false);
        }
        if (ms == 1500) { // the same channel again: the first sound stops
            S_StartSound(at200, 5, CHAN_WEAPON_, sVolcano, 0.7f, 100);
            if (ref) ref->start(volcano, at200, 5, CHAN_WEAPON_, 0.7, 100, false);
        }
        if (ms == 3000 || ms == 3100) { // CHAN_AUTO never overrides
            S_StartSound(atShot, 6, CHAN_AUTO_, sShot, 0.9f, 200);
            if (ref) ref->start(shot, atShot, 6, CHAN_AUTO_, 0.9, 200, false);
        }
        if (ms == 4000) {
            S_StopSound(5, CHAN_WEAPON_);
            if (ref) ref->stop(5, CHAN_WEAPON_);
        }
        if (ms == 5000) { // entity 7 walks away with its sound: 1 to 4 times minDist
            S_StartSound(nullptr, 7, CHAN_VOICE_, sPortal, 1.0f, 80);
            if (ref) ref->start(portal, nullptr, 7, CHAN_VOICE_, 1.0, 80, false);
        }
        if (ms >= 5000) {
            const float  x = 80.0f + 240.0f * std::min(1.0f, float(ms - 5000) / 3000.0f);
            const vec3_t p = {x, 0, 0}, vel = {0, 0, 0};
            S_UpdateEntity(7, p, vel, qfalse);
            if (ref) ref->entityAt[7] = {x, 0, 0};
        }
        if (ms == 7000) {
            Cvar_Set("s_volume", "0.5");
            if (ref) ref->master = 0.5;
        }
        if (ms == 8100) { // the interface's sound plays through the pause
            S_StartLocalSound(kDoor, CHAN_MENU_);
            if (ref) ref->start(door, nullptr, -1, CHAN_MENU_, 1.0, 160, true, true);
        }
        // the looping sound, asked for each frame from 2 s to 6 s
        S_ClearLoopingSounds();
        if (ms >= 2000 && ms < 6000) {
            const vec3_t vel = {0, 0, 0};
            S_AddLoopingSound(at50, vel, sPulse, 0.5f, 100);
            if (ms == 2000 && ref) {
                ref->start(pulse, at50, -1, CHAN_AUTO_, 0.5, 100, false);
                ref->voices.back().loop = true;
            }
        } else if (ms == 6000 && ref) {
            ref->voices.erase(std::remove_if(ref->voices.begin(), ref->voices.end(), [](const RefVoice &v) { return v.loop; }),
                              ref->voices.end());
        }
        return isPaused;
    }
};

} // namespace

FAKK_TEST(SoundTests, testScriptedSceneMatchesTheReferenceMix)
{
    T7_REQUIRE_SOUND(rig);
    const double mono = MonoGain(rig);
    XCTAssertGreaterThan(mono, 0.5, "OpenAL Soft's mono-to-mono gain");
    Scene scene;
    XCTAssertTrue(scene.ok());
    RefMixer ref;
    ref.monoGain = mono;
    std::vector<float> out;
    for (int ms = 0; ms < 10000; ms += kStepMs) {
        const bool isPaused = scene.step(ms, &ref);
        S_Update(kStepMs, isPaused ? qtrue : qfalse);
        ref.step(isPaused);
    }
    rig.take(&out);
    Cvar_Set("s_volume", "1");

    XCTAssertEqual(out.size(), ref.out.size());
    std::vector<float> diff(std::min(out.size(), ref.out.size()));
    for (size_t i = 0; i < diff.size(); i++) {
        diff[i] = out[i] - ref.out[i];
    }
    const double error = Rms(diff) / Rms(ref.out);
    std::printf("T7.2: RMS error %.4f%% over %zu frames (OpenAL Soft mono gain %.4f)\n", error * 100, diff.size(), mono);
    XCTAssertLessThan(error, 0.01);
}

// --- T7.3 ---------------------------------------------------------------------

FAKK_TEST(SoundTests, testAttenuationFollowsTheDocumentedCurve)
{
    T7_REQUIRE_SOUND(rig);
    const sfxHandle_t sfx = S_RegisterSound(kRumble);
    const std::vector<float> ref = Samples(kRumble);
    const double mono = MonoGain(rig);
    int checked = 0;
    for (float minDist : {20.0f, 80.0f, 160.0f, 640.0f, 10000.0f}) {
        for (float factor : {0.25f, 1.0f, 1.5f, 2.0f, 4.0f, 8.0f, 16.0f}) {
            const float d       = minDist * factor;
            const vec3_t origin = {d * 0.6f, d * 0.8f, 0}; // off to the side: direction must not matter
            S_StartSound(origin, 100, CHAN_AUTO_, sfx, 1.0f, minDist);
            std::vector<float> out;
            rig.run(500, &out);
            S_StopAllSounds();
            rig.run(40);
            const double gain     = Dot(out, ref) / Dot(ref, ref, 0, out.size()) / mono;
            const double expected = d <= minDist ? 1.0 : minDist / d;
            XCTAssertEqualWithAccuracy(gain, expected, expected * 0.01, "minDist %.0f at %.0f", minDist, d);
            checked++;
        }
    }
    XCTAssertEqual(checked, 35);
}

// Chunk 7.5 (no T7 test of its own): the game's EAX environment and level
// put a reverb on sounds in the world, and the underwater filter takes
// their highs off. A shot, dry and wet; the tail after it and the share of
// high frequencies tell them apart.
FAKK_TEST(SoundTests, testReverbAndUnderwaterChangeTheSound)
{
    T7_REQUIRE_SOUND(rig);
    Cvar_Set("s_reverb", "1");
    const sfxHandle_t shot = S_RegisterSound(kShot);
    const int         length = int(Samples(kShot).size());
    auto play = [&](int reverbType, float level, bool underwater) {
        S_SetReverb(reverbType, level);
        S_SetUnderwater(underwater ? qtrue : qfalse);
        const vec3_t at = {60, 0, 0};
        S_StartSound(at, 3, CHAN_WEAPON_, shot, 1.0f, 100);
        std::vector<float> out;
        rig.run(3000, &out);
        return out;
    };
    auto tail = [&](const std::vector<float> &out) {
        return Rms(std::vector<float>(out.begin() + std::min<std::ptrdiff_t>(length + 200, out.size()), out.end()));
    };
    auto highShare = [](const std::vector<float> &out) {
        double hf = 0, all = 0;
        for (size_t i = 1; i < out.size(); i++) {
            hf += double(out[i] - out[i - 1]) * (out[i] - out[i - 1]);
            all += double(out[i]) * out[i];
        }
        return all > 0 ? hf / all : 0;
    };
    const std::vector<float> dry  = play(0, 0, false);
    const std::vector<float> cave = play(8 /* cave */, 1.0f, false);
    const std::vector<float> wet  = play(0, 0, true);
    std::printf("chunk 7.5: tail after the shot dry %.5f, cave %.5f; high share dry %.4f, underwater %.4f\n", tail(dry),
                tail(cave), highShare(dry), highShare(wet));
    XCTAssertLessThan(tail(dry), 1e-4, "no reverb: silence after the shot");
    XCTAssertGreaterThan(tail(cave), 1e-3, "the cave rings on after it");
    XCTAssertLessThan(highShare(wet), highShare(dry) * 0.5, "under water the highs go");
    S_SetReverb(0, 0);
    S_SetUnderwater(qfalse);
    Cvar_Set("s_reverb", "0");
}

// --- T7.4 ---------------------------------------------------------------------

namespace {

// Every song file the soundtracks name, read through the engine.
std::map<std::string, std::string> SoundtrackSongs(std::vector<std::pair<std::string, fakk::Soundtrack>> *tracks)
{
    std::map<std::string, std::string> files; // file -> a soundtrack naming it
    fakk::GameData                     data;
    std::string                        error;
    if (!fakk::OpenGameData(fakktest::RetailDataDirectory(), data, &error)) {
        return files;
    }
    std::set<std::string> names;
    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &e : pak->entries()) {
            if (e.extension() == "mus") {
                names.insert(fakk::NormalizePakPath(e.name));
            }
        }
    }
    for (const std::string &name : names) {
        std::string text;
        if (!enginetest::ReadEngineFile(name, &text)) {
            continue;
        }
        fakk::Soundtrack track;
        if (!fakk::ParseSoundtrack(name, text, track, &error)) {
            continue;
        }
        for (const fakk::MusicSong &song : track.songs) {
            files.emplace(fakk::NormalizePakPath(song.file), name);
        }
        if (tracks) {
            tracks->emplace_back(name, track);
        }
    }
    return files;
}

} // namespace

FAKK_TEST(SoundTests, testEveryMusicTrackStreamsEndToEnd)
{
    T7_REQUIRE_SOUND(rig);
    Cvar_Set("s_loopbackKeep", "1"); // nothing is compared; keep the capture small
    const auto songs = SoundtrackSongs(nullptr);
    XCTAssertGreaterThan(songs.size(), size_t(30));
    std::string home = Cvar_VariableString("fs_homepath");
    int         played = 0, missing = 0;
    for (const auto &entry : songs) {
        const std::string &file = entry.first;
        std::string        bytes;
        if (!enginetest::ReadEngineFile(file, &bytes)) {
            missing++; // a soundtrack naming a file the game does not have
            continue;
        }
        // the decoder read from the start gives exactly the whole decode
        fakk::Sound whole;
        std::string error;
        XCTAssertTrue(fakk::DecodeSound(reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size(), whole, &error),
                      "%s: %s", file.c_str(), error.c_str());
        fakk::SoundStream stream;
        XCTAssertTrue(stream.open(std::vector<uint8_t>(bytes.begin(), bytes.end()), &error), "%s", file.c_str());
        std::vector<int16_t> streamed, chunk(4096 * 2);
        for (size_t n; (n = stream.read(chunk.data(), 4096)) > 0;) {
            streamed.insert(streamed.end(), chunk.begin(), chunk.begin() + std::ptrdiff_t(n * stream.channels()));
        }
        XCTAssertTrue(streamed == whole.samples, "%s: the streamed samples differ from the whole decode", file.c_str());

        // then through the sound system: one song, no fallback, to its end
        const std::string mus = "music/t7stream" + std::to_string(played) + ".mus";
        enginetest::WriteDiskFile(home + "/fakk/" + mus, "normal " + file + "\n");
        MUSIC_NewSoundtrack(mus.c_str());
        MUSIC_UpdateMood(1 /* normal */, 0 /* none */);
        int  underrunsBefore = 0, sources = 0, buffers = 0;
        S_BackendStats(&sources, &buffers, &underrunsBefore);
        const double seconds = whole.seconds();
        double       played_ms = 0;
        bool         started = false;
        for (int guard = 0; guard < int(seconds * 1000 / 100) + 200; guard++) {
            S_Update(100, qfalse);
            rig.take(nullptr);
            const bool playing = MUSIC_CurrentFile()[0] != 0;
            started            = started || playing;
            if (started && !playing) {
                break;
            }
            played_ms += playing ? 100 : 0;
        }
        int underruns = 0;
        S_BackendStats(&sources, &buffers, &underruns);
        XCTAssertTrue(started, "%s never started", file.c_str());
        XCTAssertEqual(underruns, underrunsBefore, "%s ran dry before its end", file.c_str());
        XCTAssertEqualWithAccuracy(played_ms / 1000.0, seconds, 0.25, "%s played for the length of the track", file.c_str());
        MUSIC_NewSoundtrack("none");
        played++;
    }
    std::printf("T7.4: %d tracks streamed end to end (%d named but absent)\n", played, missing);
}

// --- T7.5 ---------------------------------------------------------------------

FAKK_TEST(SoundTests, testMoodChangesFollowEverySoundtrack)
{
    T7_REQUIRE_SOUND(rig);
    Cvar_Set("s_loopbackKeep", "1");
    std::vector<std::pair<std::string, fakk::Soundtrack>> tracks;
    SoundtrackSongs(&tracks);
    XCTAssertEqual(tracks.size(), size_t(50), "soundtracks in the retail paks");
    const char *moods[] = {"none", "normal", "action", "suspense", "mystery", "success", "failure", "surprise",
                           "special", "aux1", "aux2", "aux3", "aux4", "aux5", "aux6", "aux7"};
    auto moodNum = [&](const std::string &m) {
        for (int i = 0; i < 16; i++) {
            if (!Q_stricmp(moods[i], m.c_str())) {
                return i;
            }
        }
        return -1;
    };
    int checks = 0;
    for (const auto &[name, track] : tracks) {
        MUSIC_NewSoundtrack("none");
        MUSIC_UpdateMood(0, 0);
        rig.run(40);
        MUSIC_NewSoundtrack(name.c_str());
        auto songFor = [&](int mood) -> const fakk::MusicSong * {
            for (const fakk::MusicSong &s : track.songs) {
                if (!Q_stricmp(s.mood.c_str(), moods[mood])) {
                    return &s;
                }
            }
            return nullptr;
        };
        auto playable = [&](const fakk::MusicSong *s) {
            std::string bytes;
            return s && enginetest::ReadEngineFile(fakk::NormalizePakPath(s->file), &bytes);
        };
        for (const fakk::MusicSong &song : track.songs) {
            const int mood = moodNum(song.mood);
            if (mood <= 0 || !playable(&song)) {
                continue; // not a mood name the game can set, or a file it lacks
            }
            MUSIC_UpdateMood(mood, 1 /* normal */);
            rig.run(40);
            XCTAssertEqual(fakk::NormalizePakPath(MUSIC_CurrentFile()), fakk::NormalizePakPath(song.file),
                           "%s: mood %s", name.c_str(), song.mood.c_str());
            rig.run(int(std::max(0.0f, song.fadeTime) * 1000) + 160);
            const bool stillPlaying = fakk::NormalizePakPath(MUSIC_CurrentFile()) == fakk::NormalizePakPath(song.file);
            if (stillPlaying) { // a song of a fifth of a second (wateraltar's rise.mp3) may be over already
                XCTAssertEqualWithAccuracy(MUSIC_CurrentGain(), song.volume, 0.02, "%s: %s's volume", name.c_str(),
                                           song.mood.c_str());
                int songVoices = 0;
                for (int v = 0; v < S_VoiceCount(); v++) {
                    sndVoiceInfo_t info;
                    S_VoiceInfo(v, &info);
                    songVoices += info.music;
                }
                XCTAssertEqual(songVoices, 1, "%s: one song once the fade is over", name.c_str());
            }
            // its end: a loop goes round, anything else hands over to the fallback
            MUSIC_SeekNearEnd(0.3f);
            rig.run(1000);
            const fakk::MusicSong *fallback = songFor(1);
            if (song.loop) {
                XCTAssertEqual(fakk::NormalizePakPath(MUSIC_CurrentFile()), fakk::NormalizePakPath(song.file),
                               "%s: %s loops", name.c_str(), song.mood.c_str());
            } else if (playable(fallback)) {
                XCTAssertEqual(fakk::NormalizePakPath(MUSIC_CurrentFile()), fakk::NormalizePakPath(fallback->file),
                               "%s: %s ends and normal follows", name.c_str(), song.mood.c_str());
            }
            checks++;
            // back to a neutral state for the next song
            MUSIC_UpdateMood(0, 0);
            rig.run(100);
        }
    }
    MUSIC_NewSoundtrack("none");
    std::printf("T7.5: %d mood changes over %zu soundtracks\n", checks, tracks.size());
    XCTAssertGreaterThan(checks, 150);
}

FAKK_TEST(SoundTests, testInterruptCutsAndRestartRewinds)
{
    T7_REQUIRE_SOUND(rig);
    Cvar_Set("s_loopbackKeep", "1");
    // a soundtrack of the test's own, from retail songs
    std::vector<std::pair<std::string, fakk::Soundtrack>> tracks;
    const auto files = SoundtrackSongs(&tracks);
    XCTAssertGreaterThan(files.size(), size_t(3));
    std::vector<std::string> playable;
    for (const auto &f : files) {
        std::string bytes;
        if (playable.size() < 3 && enginetest::ReadEngineFile(f.first, &bytes)) {
            playable.push_back(f.first);
        }
    }
    XCTAssertEqual(playable.size(), size_t(3));
    const std::string a = playable[0], b = playable[1], c = playable[2];
    const std::string home = Cvar_VariableString("fs_homepath");
    enginetest::WriteDiskFile(home + "/fakk/music/t7moods.mus",
                              "normal " + a + "\naction " + b + "\nsuspense " + c + "\n"
                              "!normal fadetime 0.5\n!action interrupt\n!suspense restart\n!suspense fadetime 0.2\n");
    MUSIC_NewSoundtrack("music/t7moods.mus");
    rig.run(1000);
    XCTAssertEqual(std::string(MUSIC_CurrentFile()), a);
    // normal resumes where it stopped
    MUSIC_UpdateMood(3, 1); // suspense
    rig.run(2000);
    XCTAssertEqual(std::string(MUSIC_CurrentFile()), c);
    MUSIC_UpdateMood(1, 1);
    rig.run(100);
    double resumed = 0;
    for (int v = 0; v < S_VoiceCount(); v++) {
        sndVoiceInfo_t info;
        S_VoiceInfo(v, &info);
        if (info.music && std::string(info.name) == a) {
            resumed = info.time;
        }
    }
    XCTAssertGreaterThan(resumed, 0.9, "normal picks up where it left off");
    // action interrupts: the old song is cut at once, no fade
    rig.run(1000);
    MUSIC_UpdateMood(2, 1);
    rig.run(40);
    int songVoices = 0;
    for (int v = 0; v < S_VoiceCount(); v++) {
        sndVoiceInfo_t info;
        S_VoiceInfo(v, &info);
        songVoices += info.music;
    }
    XCTAssertEqual(std::string(MUSIC_CurrentFile()), b);
    XCTAssertEqual(songVoices, 1, "an interrupt song cuts the old one off");
    // suspense restarts from its beginning
    MUSIC_UpdateMood(3, 1);
    rig.run(300);
    double fromStart = 99;
    for (int v = 0; v < S_VoiceCount(); v++) {
        sndVoiceInfo_t info;
        S_VoiceInfo(v, &info);
        if (info.music && std::string(info.name) == c) {
            fromStart = info.time;
        }
    }
    XCTAssertLessThan(fromStart, 0.5, "a restart song starts over");
    MUSIC_NewSoundtrack("none");
}

// --- T7.6 ---------------------------------------------------------------------

FAKK_TEST(SoundTests, testLipDataMatchesEveryLipFile)
{
    FAKK_REQUIRE_RETAIL_DATA(dir);
    XCTAssertTrue(enginetest::FilesystemUp(dir, enginetest::MakeTempDirectory("t7-lip")));
    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData(dir, data, &error), "%s", error.c_str());
    std::set<std::string> lips;
    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &e : pak->entries()) {
            if (e.extension() == "lip") {
                lips.insert(fakk::NormalizePakPath(e.name));
            }
        }
    }
    XCTAssertEqual(lips.size(), size_t(1137));
    size_t matched = 0;
    for (const std::string &lip : lips) {
        std::string text;
        XCTAssertTrue(enginetest::ReadEngineFile(lip, &text), "%s", lip.c_str());
        fakk::LipSync parsed;
        XCTAssertTrue(fakk::ParseLipSync(text, parsed, &error), "%s: %s", lip.c_str(), error.c_str());
        // the game asks by the dialogue's sound name
        const std::string sound = lip.substr(0, lip.size() - 4) + ".mp3";
        const float       length = fc::SoundLength(sound.c_str());
        int               count  = 0;
        const byte       *levels = fc::SoundAmplitudes(sound.c_str(), &count);
        bool same = std::fabs(length - parsed.seconds) < 1e-6f && count == int(parsed.levels.size());
        for (int i = 0; same && i < count; i++) {
            same = levels[i] == std::min<uint16_t>(parsed.levels[size_t(i)], 255);
        }
        XCTAssertTrue(same, "%s: length %.3f vs %.3f, %d levels vs %zu", lip.c_str(), length, parsed.seconds, count,
                      parsed.levels.size());
        matched += same;
    }
    std::printf("T7.6: %zu of %zu lip files match\n", matched, lips.size());
}

// --- T7.7 ---------------------------------------------------------------------

FAKK_TEST(SoundTests, testSixtyFourSoundsKeepTheLoopsAlive)
{
    T7_REQUIRE_SOUND(rig);
    const sfxHandle_t loops[3] = {S_RegisterSound(kPulse), S_RegisterSound(kRumble), S_RegisterSound(kQuake)};
    const sfxHandle_t shot     = S_RegisterSound(kShot);
    auto addLoops = [&]() {
        S_ClearLoopingSounds();
        for (int i = 0; i < 3; i++) {
            const vec3_t at = {float(100 * i), 50, 0}, vel = {0, 0, 0};
            S_AddLoopingSound(at, vel, loops[i], 1.0f, 100);
        }
    };
    auto count = [&](int *loopVoices, int *oneShots) {
        *loopVoices = *oneShots = 0;
        for (int v = 0; v < S_VoiceCount(); v++) {
            sndVoiceInfo_t info;
            S_VoiceInfo(v, &info);
            if (info.active && info.loop) {
                (*loopVoices)++;
            } else if (info.active && !info.music) {
                (*oneShots)++;
            }
        }
    };
    addLoops();
    rig.run(100);
    // 64 one-shots at once, then 64 more while all are still playing
    for (int round = 0; round < 2; round++) {
        for (int i = 0; i < 64; i++) {
            const vec3_t at = {float(i), float(round), 0};
            S_StartSound(at, 200 + i + 64 * round, CHAN_AUTO_, shot, 1.0f, 100);
        }
        addLoops();
        rig.run(20);
        int loopVoices = 0, oneShots = 0;
        count(&loopVoices, &oneShots);
        XCTAssertEqual(loopVoices, 3, "round %d: every loop still has its voice", round);
        XCTAssertEqual(oneShots, round == 0 ? 64 : 93, "round %d: one-shots playing (s_voices 96)", round);
    }
    // and with s_voices at its least, loops take one-shots' voices
    Cvar_Set2("s_voices", "16", qtrue);
    Cmd_ExecuteString("snd_restart");
    rig.listen({0, 0, 0});
    for (int i = 0; i < 64; i++) {
        const vec3_t at = {float(i), 0, 0};
        S_StartSound(at, 300 + i, CHAN_AUTO_, S_RegisterSound(kShot), 1.0f, 100);
    }
    addLoops();
    rig.run(20);
    int loopVoices = 0, oneShots = 0;
    count(&loopVoices, &oneShots);
    XCTAssertEqual(loopVoices, 3);
    XCTAssertEqual(oneShots, 13);
    Cvar_Set2("s_voices", "96", qtrue);
}

FAKK_TEST(SoundTests, testTenMapChangesLeakNoSource)
{
    T7_REQUIRE_SOUND(rig);
    int baseSources = -1, baseBuffers = -1;
    for (int change = 0; change < 10; change++) {
        // what the client does on a map change (CL_ShutdownCGame, CL_InitCGame)
        S_StopWorldSounds();
        S_BeginRegistration();
        const sfxHandle_t a = S_RegisterSound(kShot), b = S_RegisterSound(kPulse),
                          c = S_RegisterSound(change % 2 ? kPortal : kVolcano);
        S_EndRegistration();
        MUSIC_NewSoundtrack(change % 2 ? "music/homes1.mus" : "music/cliff.mus");
        for (int f = 0; f < 50; f++) {
            S_ClearLoopingSounds();
            const vec3_t at = {10, 0, 0}, vel = {0, 0, 0};
            S_AddLoopingSound(at, vel, b, 1, 100);
            if (f % 5 == 0) {
                S_StartSound(at, 9, CHAN_WEAPON_, a, 1, 100);
                S_StartSound(at, 10, CHAN_AUTO_, c, 1, 100);
            }
            rig.run(20);
        }
        int sources = 0, buffers = 0, underruns = 0;
        S_BackendStats(&sources, &buffers, &underruns);
        XCTAssertLessThanOrEqual(sources, S_VoiceCount(), "change %d: no more sources than voices", change);
        if (change == 1) {
            baseSources = sources;
            baseBuffers = buffers;
        } else if (change > 1) {
            XCTAssertLessThanOrEqual(sources, baseSources + 2, "change %d: sources", change);
            XCTAssertLessThanOrEqual(buffers, baseBuffers + 1, "change %d: buffers", change);
        }
    }
    MUSIC_NewSoundtrack("none");
}

// --- T7.11 to T7.13: PHASE (macOS) and switching --------------------------------
//
// PHASE renders only to a device, so these run in real time on the default
// output, quietly (s_volume 0.2).

#ifdef __APPLE__

#define T7_REQUIRE_PHASE(rig)                                                                                     \
    Rig rig;                                                                                                      \
    if (fakktest::RetailDataDirectory().empty()) {                                                                \
        XCTSkip("Retail game data not found. Set FAKK2_DATA_DIR to the \"fakk\" folder.");                        \
    }                                                                                                             \
    if (!rig.start(false, "phase")) {                                                                             \
        XCTSkip("PHASE did not start (no output device, or built without FAKK2_BUILD_PHASE)");                    \
    }                                                                                                             \
    Cvar_Set("s_volume", "0.2");

FAKK_TEST(SoundTests, testPhaseHoldsTheMixerStateEveryFrame)
{
    T7_REQUIRE_PHASE(rig);
    Scene scene;
    XCTAssertTrue(scene.ok());
    int compared = 0, frames = 0;
    for (int ms = 0; ms < 10000; ms += kStepMs) {
        const bool isPaused = scene.step(ms, nullptr);
        if (ms == 7000) {
            Cvar_Set("s_volume", "0.1");
        }
        S_Update(kStepMs, isPaused ? qtrue : qfalse);
        std::this_thread::sleep_for(std::chrono::milliseconds(kStepMs));
        frames++;
        for (int v = 0; v < S_VoiceCount(); v++) {
            float origin[3], gain, distance, back[3], backGain;
            int   state, relative, backState;
            if (!S_CoreVoiceState(v, origin, &gain, &distance, &state, &relative)) {
                continue;
            }
            XCTAssertTrue(S_BackendReadBack(v, back, &backGain, &backState), "%d ms: voice %d has no PHASE event", ms, v);
            if (!relative) {
                for (int i = 0; i < 3; i++) {
                    XCTAssertEqualWithAccuracy(back[i], origin[i], 0.01, "%d ms: voice %d position", ms, v);
                }
            }
            XCTAssertEqualWithAccuracy(backGain, gain * distance, 1e-4, "%d ms: voice %d gain", ms, v);
            XCTAssertEqual(backState, state, "%d ms: voice %d play state", ms, v);
            compared++;
        }
    }
    std::printf("T7.11: %d voice states compared over %d frames\n", compared, frames);
    XCTAssertGreaterThan(compared, 500);
}

FAKK_TEST(SoundTests, testPhaseStreamsEveryTrackWithoutUnderrun)
{
    T7_REQUIRE_PHASE(rig);
    const auto  songs = SoundtrackSongs(nullptr);
    std::string home  = Cvar_VariableString("fs_homepath");
    int         played = 0;
    for (const auto &entry : songs) {
        std::string bytes;
        if (!enginetest::ReadEngineFile(entry.first, &bytes)) {
            continue;
        }
        const std::string mus = "music/t7phase" + std::to_string(played) + ".mus";
        enginetest::WriteDiskFile(home + "/fakk/" + mus, "normal " + entry.first + "\n");
        MUSIC_NewSoundtrack(mus.c_str());
        MUSIC_UpdateMood(1, 0);
        int before = 0, sources = 0, buffers = 0, after = 0;
        S_BackendStats(&sources, &buffers, &before);
        // a track shorter than the start and the end together (wateraltar's
        // rise is 0.77 s) plays straight through
        fakk::Sound whole;
        std::string error;
        const bool  shortTrack = fakk::DecodeSound(reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size(),
                                                   whole, &error) &&
                                 whole.seconds() < 3.5;
        if (!shortTrack) {
            rig.runRealTime(1500);
            XCTAssertEqual(std::string(MUSIC_CurrentFile()), entry.first, "%s starts", entry.first.c_str());
            // its last two seconds, to the end
            MUSIC_SeekNearEnd(2.0f);
        }
        bool ended = false;
        for (int t = 0; t < 4000 && !ended; t += kStepMs) {
            rig.runRealTime(kStepMs);
            ended = MUSIC_CurrentFile()[0] == 0;
        }
        S_BackendStats(&sources, &buffers, &after);
        XCTAssertTrue(ended, "%s plays to its end", entry.first.c_str());
        XCTAssertEqual(after, before, "%s ran dry", entry.first.c_str());
        MUSIC_NewSoundtrack("none");
        played++;
    }
    std::printf("T7.12 (T7.4 under PHASE): %d tracks, start and end, no underrun\n", played);
    XCTAssertGreaterThan(played, 30);
}

FAKK_TEST(SoundTests, testPhaseKeepsTheLoopsAlive)
{
    T7_REQUIRE_PHASE(rig);
    const sfxHandle_t loops[3] = {S_RegisterSound(kPulse), S_RegisterSound(kBlast), S_RegisterSound(kQuake)};
    const sfxHandle_t shot     = S_RegisterSound(kShot);
    auto addLoops = [&]() {
        S_ClearLoopingSounds();
        for (int i = 0; i < 3; i++) {
            const vec3_t at = {float(100 * i), 50, 0}, vel = {0, 0, 0};
            S_AddLoopingSound(at, vel, loops[i], 1.0f, 100);
        }
    };
    addLoops();
    rig.runRealTime(100);
    for (int round = 0; round < 2; round++) {
        for (int i = 0; i < 64; i++) {
            const vec3_t at = {float(i), float(round), 0};
            S_StartSound(at, 200 + i + 64 * round, CHAN_AUTO_, shot, 1.0f, 100);
        }
        addLoops();
        rig.runRealTime(kStepMs);
        int loopVoices = 0, oneShots = 0;
        for (int v = 0; v < S_VoiceCount(); v++) {
            sndVoiceInfo_t info;
            S_VoiceInfo(v, &info);
            loopVoices += info.active && info.loop;
            oneShots += info.active && !info.loop && !info.music;
        }
        XCTAssertEqual(loopVoices, 3, "round %d", round);
        XCTAssertEqual(oneShots, round == 0 ? 64 : 93, "round %d", round);
    }
    // ten map changes: no source left behind
    int sources = 0, buffers = 0, underruns = 0, first = -1;
    for (int change = 0; change < 10; change++) {
        S_StopWorldSounds();
        S_BeginRegistration();
        S_RegisterSound(kShot);
        S_RegisterSound(change % 2 ? kPortal : kVolcano);
        S_EndRegistration();
        addLoops();
        rig.runRealTime(100);
        S_BackendStats(&sources, &buffers, &underruns);
        first = first < 0 ? sources : first;
        XCTAssertLessThanOrEqual(sources, first, "change %d", change);
    }
}

FAKK_TEST(SoundTests, testPhaseOutputChangeKeepsPlaying)
{
    T7_REQUIRE_PHASE(rig);
    const sfxHandle_t loop = S_RegisterSound(kPulse);
    auto addLoop = [&]() {
        S_ClearLoopingSounds();
        const vec3_t at = {50, 0, 0}, vel = {0, 0, 0};
        S_AddLoopingSound(at, vel, loop, 1.0f, 100);
    };
    addLoop();
    rig.runRealTime(300);
    // PHASE follows the system output itself; a named device is refused
    // and the sound carries on
    Cvar_Set("s_device", "no such device");
    for (int t = 0; t < 600; t += kStepMs) {
        addLoop();
        rig.runRealTime(kStepMs);
    }
    Cvar_Set("s_device", "");
    for (int t = 0; t < 600; t += kStepMs) {
        addLoop();
        rig.runRealTime(kStepMs);
    }
    sndVoiceInfo_t info{};
    int            live = 0;
    for (int v = 0; v < S_VoiceCount(); v++) {
        S_VoiceInfo(v, &info);
        live += info.active && info.loop && info.time > 1.0;
    }
    XCTAssertEqual(live, 1, "the loop played on through both changes");
}

// --- T7.14: PHASE's geometric acoustics --------------------------------------
//
// PHASE renders only to a device and reports nothing of what it hears, so
// the occlusion is read back from PHASE's own scene: the occluders in it,
// their world transforms, the listener's and the source's (S_OcclusionReadBack).
// The game's own collision model picks a sound behind a wall and one in the
// open; PHASE's scene must put walls between the listener and the first only.

namespace {

// "origin" of the level's first info_player_start, from the clip model's entities.
bool PlayerStart(vec3_t out)
{
    const std::string ents = CM_EntityString();
    const size_t      at   = ents.find("\"info_player_start\"");
    if (at == std::string::npos) {
        return false;
    }
    const size_t open = ents.rfind('{', at), close = ents.find('}', at);
    const std::string block = ents.substr(open, close - open);
    const size_t o = block.find("\"origin\"");
    return o != std::string::npos &&
           std::sscanf(block.c_str() + o + 8, " \"%f %f %f\"", &out[0], &out[1], &out[2]) == 3;
}

bool Clear(const vec3_t a, const vec3_t b)
{
    trace_t      t;
    const vec3_t zero = {0, 0, 0};
    CM_BoxTrace(&t, a, b, zero, zero, 0, CONTENTS_SOLID, 0);
    return t.fraction >= 1.0f && !t.startsolid;
}

// The voice playing nearest `at`.
int VoiceAt(const vec3_t at)
{
    int   best = -1;
    float bestD = 1e9f;
    for (int v = 0; v < S_VoiceCount(); v++) {
        float origin[3], gain, distance;
        int   state, relative;
        if (S_CoreVoiceState(v, origin, &gain, &distance, &state, &relative) && !relative) {
            const float d = std::fabs(origin[0] - at[0]) + std::fabs(origin[1] - at[1]) + std::fabs(origin[2] - at[2]);
            if (d < bestD) {
                bestD = d;
                best  = v;
            }
        }
    }
    return bestD < 1 ? best : -1;
}

// On the loaded level: the listener's ear at the player start, a point in
// the open and one behind a wall, 256 to 1536 units away (collision model).
bool PickScene(vec3_t ear, vec3_t open, vec3_t walled)
{
    if (!PlayerStart(ear)) {
        return false;
    }
    ear[2] += 48; // eye height
    if (CM_PointContents(ear, 0) & CONTENTS_SOLID) {
        return false;
    }
    bool haveOpen = false, haveWalled = false;
    for (int r = 256; r <= 1536 && !(haveOpen && haveWalled); r += 128) {
        for (int yaw = 0; yaw < 360 && !(haveOpen && haveWalled); yaw += 15) {
            const vec3_t at = {ear[0] + r * std::cos(yaw * float(M_PI) / 180), ear[1] + r * std::sin(yaw * float(M_PI) / 180),
                               ear[2]};
            if (CM_PointContents(at, 0) & (CONTENTS_SOLID | CONTENTS_WATER)) {
                continue;
            }
            const bool clear = Clear(ear, at);
            if (clear && !haveOpen) {
                VectorCopy(at, open);
                haveOpen = true;
            } else if (!clear && !haveWalled) {
                VectorCopy(at, walled);
                haveWalled = true;
            }
        }
    }
    return haveOpen && haveWalled;
}

// The process's CPU time (std::clock is that on macOS, where the PHASE tests
// that use it run; getrusage is POSIX only and broke the Windows build)
double CpuSeconds()
{
    return double(std::clock()) / CLOCKS_PER_SEC;
}

} // namespace

// s_phasegeometry 2: PHASE's own occluders
FAKK_TEST(SoundTests, testPhaseWallsOccludeTheSoundBehindThem)
{
    T7_REQUIRE_PHASE(rig);
    Cvar_Set2("s_phasegeometry", "2", qtrue);
    Cmd_ExecuteString("snd_restart");
    XCTAssertEqual(std::string(S_BackendName()), std::string("phase"));
    int checksum = 0;
    CM_LoadMap("maps/homes1.bsp", qfalse, &checksum);
    S_LoadLevelGeometry("maps/homes1.bsp");

    vec3_t ear, open, walled;
    XCTAssertTrue(PickScene(ear, open, walled), "homes1 has a sound in the open and one behind a wall");

    const sfxHandle_t loop = S_RegisterSound(kPulse);
    auto frame = [&](int ms) {
        for (int t = 0; t < ms; t += kStepMs) {
            S_ClearLoopingSounds();
            const vec3_t vel = {0, 0, 0};
            S_AddLoopingSound(open, vel, loop, 1.0f, 100);
            S_AddLoopingSound(walled, vel, loop, 1.0f, 100);
            vec3_t axis[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
            S_Respatialize(0, ear, axis);
            rig.runRealTime(kStepMs);
        }
    };
    frame(300);
    sndOcclusionReadBack_t inOpen{}, behind{};
    XCTAssertTrue(S_OcclusionReadBack(VoiceAt(open), &inOpen), "the open sound has a PHASE source");
    XCTAssertTrue(S_OcclusionReadBack(VoiceAt(walled), &behind), "the walled sound has a PHASE source");
    std::printf("T7.14: homes1 in PHASE: %d occluders, %d triangles, %d scene objects; listener (%.0f %.0f %.0f)\n",
                behind.occluders, behind.triangles, behind.sceneObjects, ear[0], ear[1], ear[2]);
    std::printf("T7.14: open sound at (%.0f %.0f %.0f): %d triangles between; walled sound at (%.0f %.0f %.0f): %d "
                "triangles between, materials 0x%x\n",
                open[0], open[1], open[2], inOpen.crossed, walled[0], walled[1], walled[2], behind.crossed,
                unsigned(behind.materials));
    XCTAssertEqual(behind.occluders, 1, "the world; no mover seen yet");
    XCTAssertGreaterThan(behind.triangles, 5000);
    XCTAssertEqual(inOpen.crossed, 0, "nothing between the listener and the open sound");
    XCTAssertGreaterThan(behind.crossed, 0, "PHASE's scene has a wall between the listener and the walled sound");

    // movers: a door put on the open sound's line occludes it; moved off, it does not
    int moverCrossed = 0, mover = -1;
    for (int n = 1; n < CM_NumInlineModels() && mover < 0; n++) {
        vec3_t mins, maxs, centre, place, angles = {0, 90, 0};
        CM_ModelBounds(CM_InlineModel(n), mins, maxs);
        for (int i = 0; i < 3; i++) {
            centre[i] = 0.5f * (mins[i] + maxs[i]);
            place[i]  = 0.5f * (ear[i] + open[i]);
        }
        // rotate about the model's own origin: put its centre, turned 90
        // degrees about z, on the midpoint
        const vec3_t turned = {-centre[1], centre[0], centre[2]};
        VectorSubtract(place, turned, place);
        for (int t = 0; t < 100; t += kStepMs) {
            S_ClearSubmodels();
            S_AddSubmodel(n, 9999, place, angles);
            frame(kStepMs);
        }
        sndOcclusionReadBack_t r{};
        S_OcclusionReadBack(VoiceAt(open), &r);
        if (r.crossed > 0) {
            mover        = n;
            moverCrossed = r.crossed;
            XCTAssertEqual(r.occluders, 2, "the world and the mover");
        }
    }
    XCTAssertGreaterThan(mover, 0, "a mover on the line occludes the open sound");
    std::printf("T7.14: mover *%d, turned and placed on the open sound's line: %d triangles between\n", mover,
                moverCrossed);
    S_ClearSubmodels();
    frame(60);
    sndOcclusionReadBack_t gone{};
    S_OcclusionReadBack(VoiceAt(open), &gone);
    XCTAssertEqual(gone.occluders, 1, "a mover not in the snapshot leaves the scene");
    XCTAssertEqual(gone.crossed, 0);

    // the cost: the game thread's S_Update, and the process's CPU (PHASE's
    // threads included), geometry on and off, twenty loops about the level
    auto cost = [&](double *updateMs, double *cpu) {
        const sfxHandle_t sfx = S_RegisterSound(kPulse);
        double            spent = 0;
        int               frames = 0;
        const double      cpu0 = CpuSeconds();
        const auto        wall0 = std::chrono::steady_clock::now();
        for (int t = 0; t < 3000; t += kStepMs) {
            S_ClearLoopingSounds();
            for (int i = 0; i < 20; i++) {
                const vec3_t at = {ear[0] + 600 * std::cos(i * 0.314f), ear[1] + 600 * std::sin(i * 0.314f), ear[2]};
                const vec3_t vel = {0, 0, 0};
                S_AddLoopingSound(at, vel, sfx, 1.0f, 100);
            }
            vec3_t axis[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
            S_Respatialize(0, ear, axis);
            const auto a = std::chrono::steady_clock::now();
            S_Update(kStepMs, qfalse);
            spent += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
            frames++;
            std::this_thread::sleep_for(std::chrono::milliseconds(kStepMs));
        }
        const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - wall0).count();
        *updateMs = spent / frames;
        *cpu      = (CpuSeconds() - cpu0) / wall;
    };
    double onMs = 0, onCpu = 0, offMs = 0, offCpu = 0;
    cost(&onMs, &onCpu);
    Cvar_Set2("s_phasegeometry", "0", qtrue);
    Cmd_ExecuteString("snd_restart");
    sndOcclusionReadBack_t off{};
    S_OcclusionReadBack(0, &off);
    XCTAssertEqual(off.occluders, 0, "s_phasegeometry 0: an empty world");
    cost(&offMs, &offCpu);
    std::printf("T7.14: S_Update %.3f ms a frame with the walls, %.3f ms without; process CPU %.1f%% of a core "
                "with, %.1f%% without\n",
                onMs, offMs, onCpu * 100, offCpu * 100);
    XCTAssertLessThan(onMs, 1.0, "the game thread's share stays under a millisecond");
    Cvar_Set2("s_phasegeometry", "2", qtrue);
    Cmd_ExecuteString("snd_restart");

    // ten map changes: the occluders go with each level, nothing is left behind
    int firstObjects = -1;
    for (int change = 0; change < 10; change++) {
        S_StopWorldSounds();
        S_FreeLevelGeometry();
        sndOcclusionReadBack_t freed{};
        S_OcclusionReadBack(0, &freed);
        XCTAssertEqual(freed.occluders, 0, "change %d: the last level's walls are gone", change);
        const char *map = change % 2 ? "maps/cliff1.bsp" : "maps/homes1.bsp";
        S_LoadLevelGeometry(map);
        frame(60);
        sndOcclusionReadBack_t now{};
        S_OcclusionReadBack(0, &now);
        XCTAssertEqual(now.occluders, 1, "change %d (%s)", change, map);
        if (change == 1) {
            firstObjects = now.sceneObjects;
        } else if (change > 1 && change % 2) {
            XCTAssertEqual(now.sceneObjects, firstObjects, "change %d: PHASE's scene holds no leftover", change);
        }
    }
    S_FreeLevelGeometry();
    Cvar_Set2("s_phasegeometry", "1", qtrue);
}

// s_phasegeometry 1 (the default): the collision model lowers a sound behind
// a wall to s_occlusion, never to silence; a door does not occlude its own
// sound; PHASE is given the lowered gain (PH_ReadBack).
FAKK_TEST(SoundTests, testOcclusionLowersButNeverSilences)
{
    T7_REQUIRE_PHASE(rig);
    Cvar_Set2("s_phasegeometry", "1", qtrue);
    Cvar_Set("s_occlusion", "0.4");
    Cmd_ExecuteString("snd_restart");
    int checksum = 0;
    CM_LoadMap("maps/homes1.bsp", qfalse, &checksum);
    S_LoadLevelGeometry("maps/homes1.bsp");
    vec3_t ear, open, walled;
    XCTAssertTrue(PickScene(ear, open, walled));

    const sfxHandle_t loop = S_RegisterSound(kPulse);
    const sfxHandle_t long1 = S_RegisterSound(kQuake);
    int  door = -1;
    int  doorEnt = 9999;
    vec3_t doorAt = {0, 0, 0}, doorAngles = {0, 0, 0};
    auto frame = [&](int ms) {
        for (int t = 0; t < ms; t += kStepMs) {
            S_ClearLoopingSounds();
            const vec3_t vel = {0, 0, 0};
            S_AddLoopingSound(open, vel, loop, 1.0f, 100);
            S_AddLoopingSound(walled, vel, loop, 1.0f, 100);
            S_ClearSubmodels();
            if (door > 0) {
                S_AddSubmodel(door, doorEnt, doorAt, doorAngles);
            }
            vec3_t axis[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
            S_Respatialize(0, ear, axis);
            rig.runRealTime(kStepMs);
        }
    };
    // gain as the core gave it, and as PHASE holds it, without the distance
    auto gains = [&](const vec3_t at, float *core, float *phase) {
        float origin[3], gain = 0, distance = 1, back[3], backGain = 0;
        int   state, relative, backState;
        const int v = VoiceAt(at);
        *core = *phase = -1;
        if (v >= 0 && S_CoreVoiceState(v, origin, &gain, &distance, &state, &relative) &&
            S_BackendReadBack(v, back, &backGain, &backState)) {
            *core  = gain;
            *phase = backGain / distance;
        }
    };
    frame(400);
    float openCore, openPhase, walledCore, walledPhase;
    gains(open, &openCore, &openPhase);
    gains(walled, &walledCore, &walledPhase);
    std::printf("T7.14 traced: open sound gain %.3f (PHASE %.3f), walled %.3f (PHASE %.3f), s_occlusion 0.4\n", openCore,
                openPhase, walledCore, walledPhase);
    XCTAssertEqualWithAccuracy(walledPhase, walledCore, 1e-3, "PHASE is given the lowered gain");
    XCTAssertLessThan(walledCore, openCore * 0.95f, "the walled sound is quieter");
    XCTAssertGreaterThanOrEqual(walledCore, openCore * 0.4f - 1e-3f, "but never below s_occlusion");

    Cvar_Set("s_occlusion", "0.8");
    frame(600);
    gains(walled, &walledCore, &walledPhase);
    XCTAssertGreaterThanOrEqual(walledCore, openCore * 0.8f - 1e-3f, "s_occlusion changes it live");
    std::printf("T7.14 traced: walled %.3f at s_occlusion 0.8\n", walledCore);
    Cvar_Set("s_occlusion", "0.4");

    // a door across the open sound's line occludes it, but not a sound of its own
    for (int n = 1; n < CM_NumInlineModels() && door < 0; n++) {
        vec3_t mins, maxs;
        CM_ModelBounds(CM_InlineModel(n), mins, maxs);
        if (maxs[2] - mins[2] < 64 || maxs[0] - mins[0] + maxs[1] - mins[1] < 64) {
            continue; // too small to cover the rays
        }
        for (int i = 0; i < 3; i++) {
            doorAt[i] = 0.5f * (ear[i] + open[i]) - 0.5f * (mins[i] + maxs[i]);
        }
        doorAt[2] = ear[2] - 0.5f * (mins[2] + maxs[2]);
        door      = n;
        frame(600);
        gains(open, &openPhase, &walledPhase);
        if (openPhase > openCore * 0.9f) {
            door = -1; // this model does not cover the line
        }
    }
    XCTAssertGreaterThan(door, 0, "a door on the open sound's line occludes it");
    float shut;
    gains(open, &shut, &walledPhase);
    std::printf("T7.14 traced: door *%d across the open sound: %.3f\n", door, shut);
    // the same door's own sound, at the open spot: not occluded by itself
    doorEnt = 500;
    S_StartSound(open, doorEnt, CHAN_BODY_, long1, 1.0f, 100);
    frame(400);
    float own = -1;
    for (int v = 0; v < S_VoiceCount(); v++) {
        sndVoiceInfo_t info;
        S_VoiceInfo(v, &info);
        float origin[3], gain, distance;
        int   state, relative;
        if (info.active && info.entnum == doorEnt && S_CoreVoiceState(v, origin, &gain, &distance, &state, &relative)) {
            own = gain;
        }
    }
    gains(open, &shut, &walledPhase);
    std::printf("T7.14 traced: the door's own sound %.3f; the loop beside it %.3f\n", own, shut);
    XCTAssertGreaterThan(own, openCore * 0.95f, "a door does not occlude its own sound");

    // the cost on the game thread: sixty loops about the level, a door placed
    double spent = 0;
    int    frames = 0;
    for (int t = 0; t < 2000; t += kStepMs) {
        S_ClearLoopingSounds();
        for (int i = 0; i < 60; i++) {
            const vec3_t at  = {ear[0] + 900 * std::cos(i * 0.105f), ear[1] + 900 * std::sin(i * 0.105f), ear[2]};
            const vec3_t vel = {0, 0, 0};
            S_AddLoopingSound(at, vel, loop, 1.0f, 100);
        }
        S_ClearSubmodels();
        S_AddSubmodel(door, 9999, doorAt, doorAngles);
        vec3_t axis[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        S_Respatialize(0, ear, axis);
        const auto a = std::chrono::steady_clock::now();
        S_Update(kStepMs, qfalse);
        spent += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
        frames++;
        std::this_thread::sleep_for(std::chrono::milliseconds(kStepMs));
    }
    std::printf("T7.14 traced: S_Update %.3f ms a frame with sixty sounds\n", spent / frames);
    if (!FAKK_SANITIZED) { // AddressSanitizer runs the traces several times slower
        XCTAssertLessThan(spent / frames, 1.0);
    }
    S_FreeLevelGeometry();
}


// fakkhouse's eden doors slide up (script_door, origin brushes): their loop
// (sound_move, played without an entity) and their one-shots (on the door's
// entity, at its middle) are heard from in front of the door, shut, opening
// and open: a door does not occlude its own sounds, and one slid into the
// wall above the doorway is not taken for a sound behind the wall.
FAKK_TEST(SoundTests, testSlidingDoorsAreHeard)
{
    T7_REQUIRE_PHASE(rig);
    Cvar_Set2("s_phasegeometry", "1", qtrue);
    Cvar_Set("s_occlusion", "0.4");
    Cmd_ExecuteString("snd_restart");
    int checksum = 0;
    CM_LoadMap("maps/fakkhouse.bsp", qfalse, &checksum);
    S_LoadLevelGeometry("maps/fakkhouse.bsp");

    const int    door   = 25; // eden_door1
    const vec3_t shutAt = {-128, -1920, 40};
    vec3_t       mins, maxs, mid;
    CM_ModelBounds(CM_InlineModel(door), mins, maxs);
    for (int i = 0; i < 3; i++) {
        mid[i] = 0.5f * (mins[i] + maxs[i]);
    }
    const float travel = maxs[2] - mins[2];
    // the listener: in the open, 192 units in front of the door, at eye height
    vec3_t ear = {0, 0, 0};
    bool   found = false;
    const vec3_t centre = {shutAt[0] + mid[0], shutAt[1] + mid[1], shutAt[2] + mid[2]};
    for (int yaw = 0; yaw < 360 && !found; yaw += 10) {
        const vec3_t at = {centre[0] + 192 * std::cos(yaw * float(M_PI) / 180),
                           centre[1] + 192 * std::sin(yaw * float(M_PI) / 180), shutAt[2] + mins[2] + 56};
        if (!(CM_PointContents(at, 0) & CONTENTS_SOLID) && Clear(at, centre)) {
            VectorCopy(at, ear);
            found = true;
        }
    }
    XCTAssertTrue(found, "a spot in front of eden_door1");
    std::printf("T7.14 door: *%d bounds (%.0f %.0f %.0f)-(%.0f %.0f %.0f), travel %.0f; listener (%.0f %.0f %.0f)\n", door,
                mins[0], mins[1], mins[2], maxs[0], maxs[1], maxs[2], travel, ear[0], ear[1], ear[2]);

    const sfxHandle_t move = S_RegisterSound("sound/doors/mechanical/machine.wav");
    const sfxHandle_t stop = S_RegisterSound(kQuake);
    const int         doorEnt = 77;
    for (float open : {0.0f, 0.5f, 1.0f}) {
        int heard = 0;
        const vec3_t at = {shutAt[0], shutAt[1], shutAt[2] + open * travel};
        const vec3_t angles = {0, 0, 0};
        vec3_t       soundAt;
        VectorAdd(at, mid, soundAt);
        S_StopWorldSounds();
        const vec3_t still = {0, 0, 0};
        S_UpdateEntity(doorEnt, soundAt, still, qfalse);
        S_StartSound(nullptr, doorEnt, CHAN_BODY_, stop, 1.0f, 200);
        for (int t = 0; t < 400; t += kStepMs) {
            S_ClearLoopingSounds();
            const vec3_t vel = {0, 0, 0};
            S_AddLoopingSound(at, vel, move, 1.0f, 200);       // cg_ents.c: the loop at lerpOrigin
            S_UpdateEntity(doorEnt, soundAt, vel, qfalse);      // CG_SetEntitySoundPosition: the middle
            S_ClearSubmodels();
            S_AddSubmodel(door, doorEnt, at, angles);
            vec3_t axis[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
            S_Respatialize(0, ear, axis);
            rig.runRealTime(kStepMs);
        }
        for (int v = 0; v < S_VoiceCount(); v++) {
            sndVoiceInfo_t info;
            S_VoiceInfo(v, &info);
            float origin[3], gain, distance;
            int   state, relative;
            if (!info.active || info.music || !S_CoreVoiceState(v, origin, &gain, &distance, &state, &relative)) {
                continue;
            }
            const float expected = 0.2f; // s_volume, nothing taken off
            std::printf("T7.14 door %.0f%% open: %s gain %.3f\n", open * 100, info.loop ? "loop" : "one-shot", gain);
            XCTAssertGreaterThan(gain, expected * 0.95f, "door %.0f%% open: its %s is heard", open * 100,
                                 info.loop ? "loop" : "one-shot");
            heard++;
        }
        XCTAssertEqual(heard, 2, "door %.0f%% open: its loop and its one-shot play", open * 100);
    }
    S_FreeLevelGeometry();
}

// PHASE's late reverb plays at the EFX preset's level, as OpenAL Soft's does:
// the stone corridor (13) at the game's level 0.63 sends 0.63 x 0.3162, and
// s_phasereverb scales it live.
FAKK_TEST(SoundTests, testPhaseReverbMatchesTheEfxLevel)
{
    T7_REQUIRE_PHASE(rig);
    Cvar_Set("s_reverb", "1");
    Cvar_Set("s_phasereverb", "1");
    const sfxHandle_t loop = S_RegisterSound(kPulse);
    auto send = [&]() {
        for (int t = 0; t < 200; t += kStepMs) {
            S_ClearLoopingSounds();
            const vec3_t at = {200, 0, 0}, vel = {0, 0, 0};
            S_AddLoopingSound(at, vel, loop, 1.0f, 100);
            rig.runRealTime(kStepMs);
        }
        const vec3_t at = {200, 0, 0};
        sndOcclusionReadBack_t r{};
        S_OcclusionReadBack(VoiceAt(at), &r);
        return r.reverbSend;
    };
    S_SetReverb(13, 0.63f); // stonecorridor, as fakkhouse sets it
    const float corridor = send();
    Cvar_Set("s_phasereverb", "0.5");
    const float halved = send();
    std::printf("T7.14 reverb: stonecorridor 0.63 sends %.4f (EFX level 0.1992), %.4f at s_phasereverb 0.5\n", corridor,
                halved);
    XCTAssertEqualWithAccuracy(corridor, 0.63f * 0.3162f, 1e-3);
    XCTAssertEqualWithAccuracy(halved, 0.63f * 0.3162f * 0.5f, 1e-3);
    Cvar_Set("s_phasereverb", "1");
    Cvar_Set("s_reverb", "0");
}
#endif // __APPLE__

// Chunk 7.8: s_hrtf switches head-related rendering (OpenAL Soft's HRTF,
// PHASE's binaural output); s_speaker_type 1, the retail options menu's
// "Headphones", turns it on when s_hrtf is left automatic.
FAKK_TEST(SoundTests, testSpatialAudioSwitches)
{
    T7_REQUIRE_SOUND(rig, false);
    int hrtf = -1, tracking = -1;
    struct Case {
        const char *backend, *hrtf, *speakers;
        int         expected;
    };
    std::vector<Case> cases = {{"openal", "1", "0", 1}, {"openal", "0", "0", 0}, {"openal", "-1", "1", 1}};
#ifdef __APPLE__
    cases.push_back({"phase", "1", "0", 1});
    cases.push_back({"phase", "0", "0", 0});
#endif
    for (const Case &c : cases) {
        Cvar_Set2("s_backend", c.backend, qtrue);
        Cvar_Set2("s_hrtf", c.hrtf, qtrue);
        Cvar_Set2("s_speaker_type", c.speakers, qtrue);
        Cmd_ExecuteString("snd_restart");
        S_SpatialState(&hrtf, &tracking);
        XCTAssertEqual(std::string(S_BackendName()), std::string(c.backend));
        XCTAssertEqual(hrtf, c.expected, "%s with s_hrtf %s, s_speaker_type %s", c.backend, c.hrtf, c.speakers);
    }
    Cvar_Set2("s_hrtf", "-1", qtrue);
    Cvar_Set2("s_speaker_type", "0", qtrue);
}

// T7.13: snd_restart between the back ends ten times, the music playing.
FAKK_TEST(SoundTests, testSwitchingBackEndsKeepsMusicAndLeaksNothing)
{
    T7_REQUIRE_SOUND(rig, false);
    Cvar_Set("s_volume", "0.2");
    Cvar_Set("s_musicvolume", "0.2");
    MUSIC_NewSoundtrack("music/homes1.mus");
    rig.runRealTime(500);
    XCTAssertNotEqual(std::string(MUSIC_CurrentFile()), std::string(""));
    int sources = 0, buffers = 0, underruns = 0;
#ifdef __APPLE__
    const char *backends[2] = {"phase", "openal"};
#else
    const char *backends[2] = {"openal", "openal"};
#endif
    int firstBuffers = -1;
    for (int i = 0; i < 10; i++) {
        Cvar_Set2("s_backend", backends[i % 2], qtrue);
        Cmd_ExecuteString("snd_restart");
        rig.listen({0, 0, 0});
        rig.runRealTime(400);
        XCTAssertEqual(std::string(S_BackendName()), std::string(backends[i % 2]), "restart %d", i);
        XCTAssertNotEqual(std::string(MUSIC_CurrentFile()), std::string(""), "restart %d: the music plays", i);
        S_BackendStats(&sources, &buffers, &underruns);
        XCTAssertLessThanOrEqual(sources, 2, "restart %d: only the song's voices hold sources", i);
        if (i >= 2) {
            XCTAssertLessThanOrEqual(buffers, firstBuffers, "restart %d: buffers", i);
        }
        firstBuffers = i == 1 ? buffers : firstBuffers;
    }
    MUSIC_NewSoundtrack("none");
}
