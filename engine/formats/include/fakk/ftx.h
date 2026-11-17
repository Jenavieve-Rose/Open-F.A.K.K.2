// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - FAKK2 texture (.ftx) header.
//
// Layout facts come from the published Ritual tool header utils/common/qfiles.h:
// three little-endian ints (width, height, has_alpha) followed by RGBA data.
// Every retail texture measured so far holds exactly one level: 12 + w * h * 4
// bytes. Mip levels are generated at load time.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace fakk {

constexpr size_t   kFtxHeaderSize   = 12;
constexpr uint32_t kFtxMaxDimension = 4096;

struct FtxHeader {
    uint32_t width    = 0;
    uint32_t height   = 0;
    bool     hasAlpha = false;
};

// Bytes of RGBA data for the top mip level.
uint64_t FtxBaseLevelBytes(const FtxHeader &header);

// Parses the header. Fails on short input or implausible dimensions.
bool ParseFtxHeader(const uint8_t *data, size_t size, FtxHeader &out, std::string *error);

// Checks a file of `fileSize` bytes can hold at least the top mip level.
bool ValidateFtxSize(const FtxHeader &header, uint64_t fileSize, std::string *error);

} // namespace fakk
