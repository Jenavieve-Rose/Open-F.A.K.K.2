// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - texture decoding to RGBA (chunk 2.3).
//
// FTX is Ritual's raw texture (utils/common/qfiles.h, ftx_t): width, height
// and has_alpha as little-endian ints, then width * height RGBA texels, top
// row first. TGA follows the Truevision TGA 2.0 specification; FAKK2 ships
// types 2 and 10 (uncompressed and RLE truecolour, 24 and 32 bits), and the
// greyscale types 3 and 11 are accepted as Quake III's loader did.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace fakk {

constexpr uint32_t kImageMaxDimension = 4096;

struct Image {
    uint32_t             width    = 0;
    uint32_t             height   = 0;
    bool                 hasAlpha = false; // FTX: the header flag; TGA: an alpha channel is present
    std::vector<uint8_t> rgba;             // width * height * 4, top row first
};

bool DecodeFtx(const uint8_t *data, size_t size, Image &out, std::string *error);
bool DecodeTga(const uint8_t *data, size_t size, Image &out, std::string *error);

// True when every texel's alpha is 255.
bool ImageIsOpaque(const Image &image);

} // namespace fakk
