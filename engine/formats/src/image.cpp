// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - texture decoding to RGBA (chunk 2.3).

#include "fakk/image.h"

#include "fakk/ftx.h"
#include "util.h"

#include <algorithm>

namespace fakk {

using detail::SetError;

bool DecodeFtx(const uint8_t *data, size_t size, Image &out, std::string *error)
{
    out = Image();
    FtxHeader header;
    if (!ParseFtxHeader(data, size, header, error) || !ValidateFtxSize(header, size, error)) {
        return false;
    }
    out.width    = header.width;
    out.height   = header.height;
    out.hasAlpha = header.hasAlpha;
    const size_t bytes = static_cast<size_t>(FtxBaseLevelBytes(header));
    out.rgba.assign(data + kFtxHeaderSize, data + kFtxHeaderSize + bytes);
    return true;
}

namespace {

constexpr size_t kTgaHeaderSize = 18;

struct TgaHeader {
    uint8_t  idLength = 0, colorMapType = 0, imageType = 0;
    uint16_t colorMapLength = 0;
    uint8_t  colorMapDepth = 0;
    uint16_t width = 0, height = 0;
    uint8_t  pixelDepth = 0, descriptor = 0;
};

} // namespace

bool DecodeTga(const uint8_t *data, size_t size, Image &out, std::string *error)
{
    out = Image();
    if (data == nullptr || size < kTgaHeaderSize) {
        SetError(error, "tga: file is shorter than the header");
        return false;
    }
    ByteReader r(data, size);
    TgaHeader  h;
    h.idLength       = r.u8();
    h.colorMapType   = r.u8();
    h.imageType      = r.u8();
    r.u16(); // first colour-map entry
    h.colorMapLength = r.u16();
    h.colorMapDepth  = r.u8();
    r.u16(); // x origin
    r.u16(); // y origin
    h.width      = r.u16();
    h.height     = r.u16();
    h.pixelDepth = r.u8();
    h.descriptor = r.u8();

    const bool rle  = h.imageType == 10 || h.imageType == 11;
    const bool grey = h.imageType == 3 || h.imageType == 11;
    if (h.imageType != 2 && h.imageType != 3 && h.imageType != 10 && h.imageType != 11) {
        SetError(error, "tga: unsupported image type " + std::to_string(h.imageType));
        return false;
    }
    if (h.colorMapType != 0) {
        SetError(error, "tga: colour-mapped images are not supported");
        return false;
    }
    if (grey ? h.pixelDepth != 8 : (h.pixelDepth != 24 && h.pixelDepth != 32)) {
        SetError(error, "tga: unsupported pixel depth " + std::to_string(h.pixelDepth));
        return false;
    }
    if (h.width == 0 || h.height == 0 || h.width > kImageMaxDimension || h.height > kImageMaxDimension) {
        SetError(error, "tga: implausible dimensions");
        return false;
    }
    if (!r.skip(h.idLength)) {
        SetError(error, "tga: truncated image id");
        return false;
    }

    const size_t pixels    = static_cast<size_t>(h.width) * h.height;
    const size_t bpp       = h.pixelDepth / 8u;
    out.width              = h.width;
    out.height             = h.height;
    out.hasAlpha           = bpp == 4;
    out.rgba.resize(pixels * 4);

    // Pixels in file order, converted to RGBA.
    std::vector<uint8_t> linear(pixels * 4);
    auto                 readPixel = [&](uint8_t *dst) {
        uint8_t p[4] = {0, 0, 0, 255};
        r.bytes(p, bpp);
        if (grey) {
            dst[0] = dst[1] = dst[2] = p[0];
            dst[3]                   = 255;
        } else {
            dst[0] = p[2];
            dst[1] = p[1];
            dst[2] = p[0];
            dst[3] = bpp == 4 ? p[3] : 255;
        }
    };
    if (!rle) {
        if (r.remaining() < pixels * bpp) {
            SetError(error, "tga: pixel data is truncated");
            return false;
        }
        for (size_t i = 0; i < pixels; ++i) {
            readPixel(&linear[i * 4]);
        }
    } else {
        size_t i = 0;
        while (i < pixels) {
            const uint8_t packet = r.u8();
            const size_t  count  = (packet & 0x7fu) + 1u;
            if (!r.ok() || count > pixels - i) {
                SetError(error, "tga: RLE packet runs past the image");
                return false;
            }
            if (packet & 0x80u) {
                uint8_t px[4];
                readPixel(px);
                for (size_t k = 0; k < count; ++k, ++i) {
                    std::copy(px, px + 4, &linear[i * 4]);
                }
            } else {
                for (size_t k = 0; k < count; ++k, ++i) {
                    readPixel(&linear[i * 4]);
                }
            }
            if (!r.ok()) {
                SetError(error, "tga: RLE data is truncated");
                return false;
            }
        }
    }
    if (!r.ok()) {
        SetError(error, "tga: pixel data is truncated");
        return false;
    }

    // Descriptor bit 5 set: the first row is the top. Otherwise it is the bottom.
    // Bit 4 set: right to left.
    const bool   topFirst    = (h.descriptor & 0x20u) != 0;
    const bool   rightToLeft = (h.descriptor & 0x10u) != 0;
    const size_t rowBytes    = static_cast<size_t>(h.width) * 4;
    for (size_t y = 0; y < h.height; ++y) {
        const size_t srcRow = topFirst ? y : h.height - 1 - y;
        for (size_t x = 0; x < h.width; ++x) {
            const size_t srcX = rightToLeft ? h.width - 1 - x : x;
            std::copy(&linear[srcRow * rowBytes + srcX * 4], &linear[srcRow * rowBytes + srcX * 4] + 4,
                      &out.rgba[y * rowBytes + x * 4]);
        }
    }
    return true;
}

bool ImageIsOpaque(const Image &image)
{
    for (size_t i = 3; i < image.rgba.size(); i += 4) {
        if (image.rgba[i] != 255) {
            return false;
        }
    }
    return true;
}

} // namespace fakk
