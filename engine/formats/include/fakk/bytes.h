// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - bounds-checked little-endian readers.
//
// Every binary loader in engine/formats reads through ByteReader. No on-disk
// structure is ever overlaid on a file buffer, so loaders are independent of
// host alignment, padding and pointer size.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace fakk {

class ByteReader {
public:
    ByteReader(const uint8_t *data, size_t size) : data_(data), size_(size) {}

    size_t size() const { return size_; }
    size_t offset() const { return offset_; }
    size_t remaining() const { return size_ - offset_; }
    bool ok() const { return ok_; }

    // Moves the cursor. Fails (and latches the error) if out of range.
    bool seek(size_t offset)
    {
        if (offset > size_) {
            ok_ = false;
            return false;
        }
        offset_ = offset;
        return true;
    }

    bool skip(size_t count)
    {
        if (count > remaining()) {
            ok_ = false;
            return false;
        }
        offset_ += count;
        return true;
    }

    uint8_t u8()
    {
        uint8_t v = 0;
        bytes(&v, 1);
        return v;
    }

    uint16_t u16()
    {
        uint8_t b[2] = {0, 0};
        bytes(b, 2);
        return static_cast<uint16_t>(b[0] | (b[1] << 8));
    }

    uint32_t u32()
    {
        uint8_t b[4] = {0, 0, 0, 0};
        bytes(b, 4);
        return static_cast<uint32_t>(b[0]) | (static_cast<uint32_t>(b[1]) << 8)
             | (static_cast<uint32_t>(b[2]) << 16) | (static_cast<uint32_t>(b[3]) << 24);
    }

    int32_t i32() { return static_cast<int32_t>(u32()); }

    float f32()
    {
        const uint32_t bits = u32();
        float          v;
        std::memcpy(&v, &bits, sizeof(v));
        return v;
    }

    // Copies `count` bytes out. On underrun the destination is zero-filled and
    // the reader is marked failed.
    bool bytes(void *dst, size_t count)
    {
        if (count > remaining()) {
            std::memset(dst, 0, count);
            ok_ = false;
            return false;
        }
        std::memcpy(dst, data_ + offset_, count);
        offset_ += count;
        return true;
    }

private:
    const uint8_t *data_;
    size_t         size_;
    size_t         offset_ = 0;
    bool           ok_     = true;
};

} // namespace fakk
