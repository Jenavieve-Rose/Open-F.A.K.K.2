// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - sounds, soundtracks, lip-sync data and sound alias lists (chunk 2.8).
#include "fakk/audio.h"

#include "fakk/bytes.h"
#include "fakk/script.h"
#include "util.h"

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>

// minimp3 is compiled here, layer III only and without SIMD: the scalar path
// gives the same samples on every architecture (with -ffp-contract=off).
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wshadow"
#elif defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#include "minimp3.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace fakk {

using detail::SetError;

namespace {

constexpr uint16_t kWaveFormatPcm = 1;
constexpr uint16_t kWaveFormatMp3 = 0x55;

bool IsRiffWave(const uint8_t *data, size_t size)
{
    return size >= 12 && std::memcmp(data, "RIFF", 4) == 0 && std::memcmp(data + 8, "WAVE", 4) == 0;
}

bool CheckFormat(uint32_t rate, uint32_t channels, std::string *error)
{
    if (rate < kSoundMinRate || rate > kSoundMaxRate) {
        SetError(error, "sound: sample rate " + std::to_string(rate) + " is out of range");
        return false;
    }
    if (channels < 1 || channels > kSoundMaxChannels) {
        SetError(error, "sound: " + std::to_string(channels) + " channels");
        return false;
    }
    return true;
}

} // namespace

bool DecodeMp3Stream(const uint8_t *data, size_t size, Sound &out, std::string *error)
{
    out = Sound{};
    out.mp3 = true;
    if (!data || size == 0 || size > kSoundMaxBytes) {
        SetError(error, "mp3: empty or larger than " + std::to_string(kSoundMaxBytes) + " bytes");
        return false;
    }
    // An ID3v2 tag: "ID3", version, flags, then a 28-bit synch-safe size.
    size_t offset = 0;
    if (size >= 10 && std::memcmp(data, "ID3", 3) == 0) {
        const uint32_t tag = (uint32_t{data[6]} & 0x7f) << 21 | (uint32_t{data[7]} & 0x7f) << 14
                           | (uint32_t{data[8]} & 0x7f) << 7 | (uint32_t{data[9]} & 0x7f);
        offset = 10 + size_t{tag} + ((data[5] & 0x10) ? 10 : 0);
        if (offset >= size) {
            SetError(error, "mp3: ID3 tag runs past the end");
            return false;
        }
    }

    mp3dec_t decoder;
    mp3dec_init(&decoder);
    int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    while (offset < size) {
        mp3dec_frame_info_t info{};
        const size_t        left = size - offset;
        const int frames = mp3dec_decode_frame(&decoder, data + offset, static_cast<int>(left), pcm, &info);
        if (info.frame_bytes <= 0) {
            break; // nothing more that looks like a frame
        }
        offset += static_cast<size_t>(info.frame_bytes);
        if (frames <= 0) {
            continue; // skipped data, or a frame that only primes the bit reservoir
        }
        if (out.channels == 0) {
            if (info.layer != 3) {
                SetError(error, "mp3: layer " + std::to_string(info.layer) + ", not III");
                return false;
            }
            if (!CheckFormat(static_cast<uint32_t>(info.hz), static_cast<uint32_t>(info.channels), error)) {
                return false;
            }
            out.rate     = static_cast<uint32_t>(info.hz);
            out.channels = static_cast<uint16_t>(info.channels);
        } else if (static_cast<uint32_t>(info.hz) != out.rate || static_cast<uint16_t>(info.channels) != out.channels) {
            SetError(error, "mp3: the stream changes format at byte " + std::to_string(offset));
            return false;
        }
        if (out.frames() + static_cast<size_t>(frames) > kSoundMaxFrames) {
            SetError(error, "mp3: longer than " + std::to_string(kSoundMaxFrames) + " frames");
            return false;
        }
        out.samples.insert(out.samples.end(), pcm, pcm + static_cast<size_t>(frames) * out.channels);
    }
    if (out.samples.empty()) {
        SetError(error, "mp3: no layer III frames");
        return false;
    }
    return true;
}

bool DecodeWav(const uint8_t *data, size_t size, Sound &out, std::string *error)
{
    out = Sound{};
    if (!data || size > kSoundMaxBytes || !IsRiffWave(data, size)) {
        SetError(error, "wav: missing RIFF/WAVE chunks");
        return false;
    }
    ByteReader r(data, size);
    r.seek(12);
    bool           haveFormat = false;
    uint16_t       format = 0, channels = 0, bits = 0;
    uint32_t       rate = 0;
    const uint8_t *body = nullptr;
    size_t         bodySize = 0;
    int64_t        cue = -1;
    for (size_t chunks = 0; r.remaining() >= 8; ++chunks) {
        if (chunks == kSoundMaxChunks) {
            SetError(error, "wav: more than " + std::to_string(kSoundMaxChunks) + " chunks");
            return false;
        }
        char id[4];
        r.bytes(id, 4);
        const uint32_t length = r.u32();
        const size_t   start  = r.offset();
        if (length > r.remaining()) {
            SetError(error, "wav: chunk '" + std::string(id, 4) + "' runs past the end");
            return false;
        }
        if (std::memcmp(id, "fmt ", 4) == 0) {
            if (length < 16) {
                SetError(error, "wav: fmt chunk is " + std::to_string(length) + " bytes");
                return false;
            }
            format   = r.u16();
            channels = r.u16();
            rate     = r.u32();
            r.u32(); // bytes per second
            r.u16(); // block align
            bits       = r.u16();
            haveFormat = true;
        } else if (std::memcmp(id, "data", 4) == 0) {
            body     = data + start;
            bodySize = length;
        } else if (std::memcmp(id, "fact", 4) == 0 && length >= 4) {
            out.factFrames = r.u32();
        } else if (std::memcmp(id, "cue ", 4) == 0 && length >= 28) {
            // Count, then cue points of 24 bytes; the first point's sample offset (+20).
            const uint32_t count = r.u32();
            r.skip(20);
            const uint32_t sample = r.u32();
            if (count > 0) {
                cue = sample;
            }
        }
        r.seek(start + length + (length & 1u));
        if (!r.ok()) {
            break; // an odd final chunk without its pad byte
        }
    }
    if (!haveFormat) {
        SetError(error, "wav: missing fmt chunk");
        return false;
    }
    if (!body) {
        SetError(error, "wav: missing data chunk");
        return false;
    }
    if (format == kWaveFormatMp3) {
        const uint32_t fact = out.factFrames; // DecodeMp3Stream starts from a fresh Sound
        if (!DecodeMp3Stream(body, bodySize, out, error)) {
            return false;
        }
        out.factFrames = fact;
    } else if (format == kWaveFormatPcm) {
        if (!CheckFormat(rate, channels, error)) {
            return false;
        }
        if (bits != 8 && bits != 16) {
            SetError(error, "wav: " + std::to_string(bits) + "-bit samples");
            return false;
        }
        const size_t frameBytes = size_t{channels} * (bits / 8u);
        const size_t frames     = bodySize / frameBytes;
        if (frames > kSoundMaxFrames) {
            SetError(error, "wav: longer than " + std::to_string(kSoundMaxFrames) + " frames");
            return false;
        }
        out.rate       = rate;
        out.channels   = channels;
        out.sourceBits = bits;
        out.samples.resize(frames * channels);
        for (size_t i = 0; i < out.samples.size(); ++i) {
            if (bits == 8) {
                out.samples[i] = static_cast<int16_t>((int32_t{body[i]} - 128) * 256);
            } else {
                out.samples[i] = static_cast<int16_t>(uint16_t{body[2 * i]} | uint16_t{body[2 * i + 1]} << 8);
            }
        }
    } else {
        SetError(error, "wav: format " + std::to_string(format) + " is neither PCM nor MPEG layer III");
        return false;
    }
    if (cue >= 0) {
        if (static_cast<uint64_t>(cue) >= out.frames()) {
            SetError(error, "wav: the loop starts at frame " + std::to_string(cue) + " of " + std::to_string(out.frames()));
            return false;
        }
        out.loopStart = cue;
    }
    return true;
}

bool DecodeSound(const uint8_t *data, size_t size, Sound &out, std::string *error)
{
    if (data && IsRiffWave(data, size)) {
        return DecodeWav(data, size, out, error);
    }
    return DecodeMp3Stream(data, size, out, error);
}

// ---------------------------------------------------------------------------
// Text formats

namespace {

bool Tokens(const std::string &text, std::vector<ScriptToken> &tokens, std::string *error)
{
    if (text.size() > kTextMaxBytes) {
        SetError(error, "text file is larger than " + std::to_string(kTextMaxBytes) + " bytes");
        return false;
    }
    return Tokenize(text, tokens, error);
}

bool ParseFloat(const std::string &s, float &out)
{
    if (s.empty()) {
        return false;
    }
    char        *end = nullptr;
    const double v   = std::strtod(s.c_str(), &end);
    if (*end != '\0' || !std::isfinite(v) || std::fabs(v) > 1e9) {
        return false;
    }
    out = static_cast<float>(v);
    return true;
}

bool ParseInt(const std::string &s, int64_t &out)
{
    if (s.empty()) {
        return false;
    }
    char     *end = nullptr;
    const long long v = std::strtoll(s.c_str(), &end, 10);
    if (*end != '\0') {
        return false;
    }
    out = v;
    return true;
}

} // namespace

bool ParseSoundtrack(const std::string &name, const std::string &text, Soundtrack &out, std::string *error)
{
    out = Soundtrack{};
    std::vector<ScriptToken> tokens;
    if (!Tokens(text, tokens, error)) {
        return false;
    }
    ScriptCursor cursor(tokens);
    auto problem = [&](int32_t line, const std::string &message) { out.unknown.push_back({name, line, message}); };
    while (!cursor.atEnd()) {
        const ScriptToken       &first = cursor.next();
        const int32_t            line  = first.line;
        std::vector<std::string> args  = cursor.restOfLine();
        args.insert(args.begin(), first.text);
        if (EqualsNoCase(args[0], "path")) {
            if (args.size() < 2) {
                problem(line, "path without a directory");
                continue;
            }
            out.path = args[1];
            if (!out.path.empty() && out.path.back() != '/' && out.path.back() != '\\') {
                out.path += '/';
            }
        } else if (args[0][0] == '!') {
            const std::string mood = args[0].substr(1);
            MusicSong        *song = nullptr;
            for (MusicSong &s : out.songs) {
                if (EqualsNoCase(s.mood, mood)) {
                    song = &s;
                    break;
                }
            }
            if (!song) {
                problem(line, "song " + mood + " not found");
                continue;
            }
            const std::string command = args.size() > 1 ? args[1] : "";
            float             value   = 0;
            if (EqualsNoCase(command, "volume") || EqualsNoCase(command, "fadetime")) {
                if (args.size() < 3 || !ParseFloat(args[2], value)) {
                    // The retail loader used atof() of whatever followed: nothing reads as 0.
                    problem(line, command + " without a number for song " + mood + " (read as 0)");
                    value = 0;
                }
                (EqualsNoCase(command, "volume") ? song->volume : song->fadeTime) = value;
            } else if (EqualsNoCase(command, "loop")) {
                song->loop = true;
            } else if (EqualsNoCase(command, "restart")) {
                song->restart = true;
            } else if (EqualsNoCase(command, "interrupt")) {
                song->interrupt = true;
            } else {
                problem(line, "unknown command " + command + " for song " + mood);
            }
        } else {
            if (out.songs.size() == kMusicMaxSongs) {
                problem(line, "too many songs, skipping " + args[0]);
                continue;
            }
            MusicSong song;
            song.line = line;
            if (args.size() > 1) {
                song.mood = args[0];
                song.file = out.path + args[1];
            } else {
                // A bare file name: the mood is the name without its extension.
                const size_t dot = args[0].rfind('.');
                song.mood        = args[0].substr(0, dot);
                song.file        = out.path + args[0];
            }
            out.songs.push_back(song);
        }
    }
    if (out.songs.empty()) {
        SetError(error, name + ": no songs defined");
        return false;
    }
    return true;
}

bool ParseLipSync(const std::string &text, LipSync &out, std::string *error)
{
    out = LipSync{};
    if (text.size() > kTextMaxBytes) {
        SetError(error, "lip: larger than " + std::to_string(kTextMaxBytes) + " bytes");
        return false;
    }
    std::vector<std::string> values;
    size_t                   i = 0;
    while (i < text.size()) {
        while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i]))) {
            ++i;
        }
        const size_t start = i;
        while (i < text.size() && !std::isspace(static_cast<unsigned char>(text[i]))) {
            ++i;
        }
        if (i > start) {
            if (values.size() > kLipMaxSamples) {
                SetError(error, "lip: more than " + std::to_string(kLipMaxSamples) + " samples");
                return false;
            }
            values.emplace_back(text, start, i - start);
        }
    }
    if (values.empty() || !ParseFloat(values[0], out.seconds) || out.seconds <= 0 || out.seconds > kLipMaxSeconds) {
        SetError(error, "lip: the first value is not a length in seconds");
        return false;
    }
    out.levels.reserve(values.size() - 1);
    for (size_t v = 1; v < values.size(); ++v) {
        int64_t level = 0;
        if (!ParseInt(values[v], level) || level < 0 || level > 65535) {
            SetError(error, "lip: sample " + std::to_string(v) + " ('" + values[v] + "') is not a level");
            return false;
        }
        out.levels.push_back(static_cast<uint16_t>(level));
    }
    return true;
}

const std::string *SoundEntity::value(const std::string &key) const
{
    for (const auto &kv : keys) {
        if (EqualsNoCase(kv.first, key)) {
            return &kv.second;
        }
    }
    return nullptr;
}

bool ParseSoundManagerFile(const std::string &name, const std::string &text, SoundManagerFile &out, std::string *error)
{
    out = SoundManagerFile{};
    std::vector<ScriptToken> tokens;
    if (!Tokens(text, tokens, error)) {
        return false;
    }
    ScriptCursor cursor(tokens);
    bool         ended = false;
    while (!cursor.atEnd() && !ended) {
        const ScriptToken &first = cursor.next();
        if (EqualsNoCase(first.text, "end")) {
            ended = true;
            break;
        }
        if (!EqualsNoCase(first.text, "spawn")) {
            SetError(error, name + ":" + std::to_string(first.line) + ": expected spawn or end, found '" + first.text + "'");
            return false;
        }
        const std::vector<std::string> args = cursor.restOfLine();
        if (args.empty() || args.size() % 2 == 0) {
            SetError(error, name + ":" + std::to_string(first.line) + ": spawn needs a class and key/value pairs");
            return false;
        }
        if (out.entities.size() == kSoundManagerMaxEntities || args.size() / 2 > kSoundManagerMaxKeys) {
            SetError(error, name + ":" + std::to_string(first.line) + ": too many entities or keys");
            return false;
        }
        SoundEntity entity;
        entity.className = args[0];
        entity.line      = first.line;
        for (size_t k = 1; k + 1 < args.size(); k += 2) {
            entity.keys.emplace_back(args[k], args[k + 1]);
        }
        static const char *const kClasses[] = {"TriggerSpeaker", "RandomSpeaker", "TriggerMusic", "TriggerReverb"};
        bool                     known      = false;
        for (const char *c : kClasses) {
            known = known || EqualsNoCase(entity.className, c);
        }
        if (!known) {
            out.unknown.push_back({name, first.line, "class " + entity.className});
        }
        out.entities.push_back(std::move(entity));
    }
    if (!ended) {
        SetError(error, name + ": no closing end");
        return false;
    }
    return true;
}

bool ParseAlias(const std::vector<std::string> &args, SoundAlias &out, std::string *error)
{
    out = SoundAlias{};
    if (args.size() < 3) {
        SetError(error, "alias: needs a name and a file");
        return false;
    }
    out.name = args[1];
    out.file = args[2];
    for (size_t i = 3; i < args.size(); ++i) {
        const std::string &p = args[i];
        // The value after a parameter, when there is one that reads as a number.
        auto number = [&](float &v) {
            if (i + 1 < args.size() && ParseFloat(args[i + 1], v)) {
                ++i;
                return true;
            }
            return false;
        };
        float v = 0;
        if (EqualsNoCase(p, "weight")) {
            if (number(v) && v >= 0) {
                out.weight = v;
            } else {
                out.problems.push_back("Weight value out of range in " + out.name + " alias");
            }
        } else if (EqualsNoCase(p, "maxuse")) {
            if (number(v) && v >= 0 && v <= 1e6f && v == std::floor(v)) {
                out.maxUse = static_cast<int32_t>(v);
            } else {
                out.problems.push_back("Maximum use value out of range in " + out.name + " alias");
            }
        } else if (EqualsNoCase(p, "timeout")) {
            if (number(v) && v >= 0) {
                out.timeout = v;
            } else {
                out.problems.push_back("Timeout value out of range in " + out.name + " alias");
            }
        } else if (EqualsNoCase(p, "stop")) {
            out.stop = true;
        } else if (EqualsNoCase(p, "global")) {
            out.global = true;
        } else {
            out.problems.push_back("Unknown parameter for " + out.name + " alias");
        }
    }
    return true;
}

void AliasList::add(const SoundAlias &alias)
{
    for (SoundAlias &a : aliases) {
        if (EqualsNoCase(a.name, alias.name)) {
            if (!EqualsNoCase(a.file, alias.file)) {
                duplicates.push_back(alias.name);
            }
            a = alias; // the later definition replaces the earlier one
            return;
        }
    }
    aliases.push_back(alias);
}

std::vector<const SoundAlias *> AliasList::candidates(const std::string &name) const
{
    std::vector<const SoundAlias *> found;
    for (const SoundAlias &a : aliases) {
        if (a.name.size() < name.size() || !EqualsNoCase(std::string_view(a.name).substr(0, name.size()), name)) {
            continue;
        }
        bool digits = true;
        for (size_t i = name.size(); i < a.name.size(); ++i) {
            digits = digits && std::isdigit(static_cast<unsigned char>(a.name[i]));
        }
        if (digits) {
            found.push_back(&a);
        }
    }
    return found;
}

const SoundAlias *AliasList::pick(const std::string &name, float roll) const
{
    const std::vector<const SoundAlias *> found = candidates(name);
    float                                 total = 0;
    for (const SoundAlias *a : found) {
        total += a->weight;
    }
    if (found.empty()) {
        return nullptr;
    }
    if (total <= 0) {
        return found.front();
    }
    float target = roll * total;
    for (const SoundAlias *a : found) {
        if (target < a->weight) {
            return a;
        }
        target -= a->weight;
    }
    return found.back();
}

} // namespace fakk
