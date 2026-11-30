// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - sounds decoded a piece at a time (chunk 7.2).
//
// The game streams its music (.mus songs, MP3) and lengthy dialogue instead of
// decoding them whole. SoundStream reads the formats DecodeSound reads (RIFF
// PCM, RIFF-wrapped MP3, bare MP3) and, read from the start, gives exactly
// DecodeSound's samples: the MP3 path runs the same decoder over the same
// frames in the same order.
#include "fakk/audio.h"

#include "fakk/bytes.h"
#include "util.h"

#include <algorithm>
#include <cstring>

// minimp3's implementation is compiled in minimp3_impl.c.
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#include "minimp3.h"

namespace fakk {

using detail::SetError;

namespace {

constexpr uint16_t kFormatPcm = 1;
constexpr uint16_t kFormatMp3 = 0x55;
// Frames decoded before a seek target so the bit reservoir (up to 511 bytes,
// a few frames) is full again.
constexpr size_t kMp3SeekPriming = 8;

bool IsRiff(const uint8_t *data, size_t size)
{
    return size >= 12 && std::memcmp(data, "RIFF", 4) == 0 && std::memcmp(data + 8, "WAVE", 4) == 0;
}

size_t SkipId3(const uint8_t *data, size_t size)
{
    if (size >= 10 && std::memcmp(data, "ID3", 3) == 0) {
        const uint32_t tag = (uint32_t{data[6]} & 0x7f) << 21 | (uint32_t{data[7]} & 0x7f) << 14
                           | (uint32_t{data[8]} & 0x7f) << 7 | (uint32_t{data[9]} & 0x7f);
        return 10 + size_t{tag} + ((data[5] & 0x10) ? 10 : 0);
    }
    return 0;
}

} // namespace

struct SoundStream::Mp3 {
    mp3dec_t decoder{};
    // Each frame's byte offset in body_ and the frame number it starts at.
    std::vector<size_t>   offsets;
    std::vector<uint64_t> starts;
    size_t                offset = 0; // next byte to decode
    size_t                next   = 0; // index of the frame at `offset`
    int16_t               pcm[MINIMP3_MAX_SAMPLES_PER_FRAME]{};
    size_t                pcmFrames = 0; // decoded, not yet read
    size_t                pcmRead   = 0;
    bool                  ended     = false;
};

SoundStream::SoundStream() = default;
SoundStream::~SoundStream() = default;

void SoundStream::close()
{
    bytes_.clear();
    bytes_.shrink_to_fit();
    mp3State_.reset();
    body_      = nullptr;
    bodySize_  = 0;
    rate_      = 0;
    channels_  = 0;
    bits_      = 0;
    mp3_       = false;
    loopStart_ = -1;
    frames_    = 0;
    position_  = 0;
}

bool SoundStream::open(std::vector<uint8_t> bytes, std::string *error)
{
    close();
    if (bytes.empty() || bytes.size() > kSoundMaxBytes) {
        SetError(error, "stream: empty or larger than " + std::to_string(kSoundMaxBytes) + " bytes");
        return false;
    }
    bytes_ = std::move(bytes);
    const uint8_t *data = bytes_.data();
    const size_t   size = bytes_.size();

    uint16_t format = kFormatMp3, channels = 0, bits = 0;
    uint32_t rate = 0;
    int64_t  cue  = -1;
    if (IsRiff(data, size)) {
        ByteReader r(data, size);
        r.seek(12);
        bool haveFormat = false;
        for (size_t chunks = 0; r.remaining() >= 8 && chunks < kSoundMaxChunks; ++chunks) {
            char id[4];
            r.bytes(id, 4);
            const uint32_t length = r.u32();
            const size_t   start  = r.offset();
            if (length > r.remaining()) {
                close();
                SetError(error, "stream: chunk '" + std::string(id, 4) + "' runs past the end");
                return false;
            }
            if (std::memcmp(id, "fmt ", 4) == 0 && length >= 16) {
                format   = r.u16();
                channels = r.u16();
                rate     = r.u32();
                r.u32();
                r.u16();
                bits       = r.u16();
                haveFormat = true;
            } else if (std::memcmp(id, "data", 4) == 0) {
                body_     = data + start;
                bodySize_ = length;
            } else if (std::memcmp(id, "cue ", 4) == 0 && length >= 28) {
                const uint32_t count = r.u32();
                r.skip(20);
                const uint32_t sample = r.u32();
                if (count > 0) {
                    cue = sample;
                }
            }
            r.seek(start + length + (length & 1u));
            if (!r.ok()) {
                break;
            }
        }
        if (!haveFormat || !body_) {
            close();
            SetError(error, "stream: missing fmt or data chunk");
            return false;
        }
    } else {
        const size_t skip = SkipId3(data, size);
        if (skip >= size) {
            close();
            SetError(error, "stream: ID3 tag runs past the end");
            return false;
        }
        body_     = data + skip;
        bodySize_ = size - skip;
    }

    if (format == kFormatPcm) {
        if (rate < kSoundMinRate || rate > kSoundMaxRate || channels < 1 || channels > kSoundMaxChannels
            || (bits != 8 && bits != 16)) {
            close();
            SetError(error, "stream: unsupported PCM format");
            return false;
        }
        rate_      = rate;
        channels_  = channels;
        bits_      = bits;
        frames_    = bodySize_ / (size_t{channels} * (bits / 8u));
        loopStart_ = cue >= 0 && static_cast<uint64_t>(cue) < frames_ ? cue : -1;
        return true;
    }
    if (format != kFormatMp3) {
        close();
        SetError(error, "stream: format " + std::to_string(format) + " is neither PCM nor MPEG layer III");
        return false;
    }

    // Index the frames from their headers (no decoding: pcm is null).
    auto     state = std::make_unique<Mp3>();
    mp3dec_t scan;
    mp3dec_init(&scan);
    size_t   offset = 0;
    uint64_t total  = 0;
    while (offset < bodySize_) {
        mp3dec_frame_info_t info{};
        const int           samples = mp3dec_decode_frame(&scan, body_ + offset, static_cast<int>(bodySize_ - offset),
                                                          nullptr, &info);
        if (info.frame_bytes <= 0) {
            break;
        }
        if (samples > 0) {
            if (rate_ == 0) {
                if (info.layer != 3 || info.hz < static_cast<int>(kSoundMinRate) || info.hz > static_cast<int>(kSoundMaxRate)
                    || info.channels < 1 || info.channels > kSoundMaxChannels) {
                    close();
                    SetError(error, "stream: not a usable MPEG layer III stream");
                    return false;
                }
                rate_     = static_cast<uint32_t>(info.hz);
                channels_ = static_cast<uint16_t>(info.channels);
            } else if (static_cast<uint32_t>(info.hz) != rate_ || static_cast<uint16_t>(info.channels) != channels_) {
                break; // DecodeMp3Stream refuses such a stream; streaming ends here
            }
            state->offsets.push_back(offset);
            state->starts.push_back(total);
            total += static_cast<uint64_t>(samples);
        }
        offset += static_cast<size_t>(info.frame_bytes);
    }
    if (rate_ == 0 || total == 0) {
        close();
        SetError(error, "stream: no layer III frames");
        return false;
    }
    mp3_    = true;
    frames_ = total;
    mp3dec_init(&state->decoder);
    mp3State_ = std::move(state);
    return true;
}

size_t SoundStream::read(int16_t *out, size_t maxFrames)
{
    if (!isOpen() || !out || maxFrames == 0) {
        return 0;
    }
    if (!mp3_) {
        const uint64_t left = frames_ > position_ ? frames_ - position_ : 0;
        const size_t   n    = static_cast<size_t>(std::min<uint64_t>(left, maxFrames));
        const size_t   samples = n * channels_;
        const size_t   first   = static_cast<size_t>(position_) * channels_;
        for (size_t i = 0; i < samples; ++i) {
            const size_t s = first + i;
            if (bits_ == 8) {
                out[i] = static_cast<int16_t>((int32_t{body_[s]} - 128) * 256);
            } else {
                out[i] = static_cast<int16_t>(uint16_t{body_[2 * s]} | uint16_t{body_[2 * s + 1]} << 8);
            }
        }
        position_ += n;
        return n;
    }

    Mp3   &m    = *mp3State_;
    size_t done = 0;
    while (done < maxFrames) {
        if (m.pcmRead < m.pcmFrames) {
            const size_t n = std::min(maxFrames - done, m.pcmFrames - m.pcmRead);
            std::memcpy(out + done * channels_, m.pcm + m.pcmRead * channels_, n * channels_ * sizeof(int16_t));
            m.pcmRead += n;
            done += n;
            position_ += n;
            continue;
        }
        if (m.ended || m.offset >= bodySize_) {
            break;
        }
        // The same loop as DecodeMp3Stream: decode, step by frame_bytes, skip
        // frames that give nothing.
        mp3dec_frame_info_t info{};
        const int frames = mp3dec_decode_frame(&m.decoder, body_ + m.offset, static_cast<int>(bodySize_ - m.offset),
                                               m.pcm, &info);
        if (info.frame_bytes <= 0) {
            m.ended = true;
            break;
        }
        m.offset += static_cast<size_t>(info.frame_bytes);
        if (frames <= 0) {
            continue;
        }
        if (static_cast<uint32_t>(info.hz) != rate_ || static_cast<uint16_t>(info.channels) != channels_) {
            m.ended = true;
            break;
        }
        m.pcmFrames = static_cast<size_t>(frames);
        m.pcmRead   = 0;
    }
    return done;
}

bool SoundStream::seek(uint64_t frame)
{
    if (!isOpen()) {
        return false;
    }
    frame = std::min(frame, frames_);
    if (!mp3_) {
        position_ = frame;
        return true;
    }
    Mp3 &m = *mp3State_;
    mp3dec_init(&m.decoder);
    m.pcmFrames = m.pcmRead = 0;
    m.ended                 = false;
    if (frame == 0) {
        m.offset  = 0;
        position_ = 0;
        return true;
    }
    // The indexed frame holding the target, then a few frames back.
    const auto   it    = std::upper_bound(m.starts.begin(), m.starts.end(), frame);
    const size_t index = static_cast<size_t>(it - m.starts.begin()) - 1;
    const size_t from  = index > kMp3SeekPriming ? index - kMp3SeekPriming : 0;
    m.offset           = from == 0 ? 0 : m.offsets[from];
    // Decode the priming frames and throw them away; each indexed frame's
    // samples start at its header position.
    for (size_t f = from; f < index; ++f) {
        mp3dec_frame_info_t info{};
        mp3dec_decode_frame(&m.decoder, body_ + m.offsets[f], static_cast<int>(bodySize_ - m.offsets[f]), m.pcm, &info);
    }
    m.offset = m.offsets[index];
    mp3dec_frame_info_t info{};
    const int frames = mp3dec_decode_frame(&m.decoder, body_ + m.offset, static_cast<int>(bodySize_ - m.offset), m.pcm, &info);
    m.offset += info.frame_bytes > 0 ? static_cast<size_t>(info.frame_bytes) : bodySize_;
    m.pcmFrames = frames > 0 ? static_cast<size_t>(frames) : 0;
    m.pcmRead   = std::min(m.pcmFrames, static_cast<size_t>(frame - m.starts[index]));
    position_   = m.starts[index] + m.pcmRead;
    return true;
}

} // namespace fakk
