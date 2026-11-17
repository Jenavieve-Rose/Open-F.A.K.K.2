// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - FAKK2 texture (.ftx) header.

#include "fakk/ftx.h"

#include "fakk/bytes.h"

namespace fakk {

namespace {

void SetError(std::string *error, const std::string &message)
{
    if (error) {
        *error = message;
    }
}

} // namespace

uint64_t FtxBaseLevelBytes(const FtxHeader &header)
{
    return static_cast<uint64_t>(header.width) * header.height * 4;
}

bool ParseFtxHeader(const uint8_t *data, size_t size, FtxHeader &out, std::string *error)
{
    if (data == nullptr || size < kFtxHeaderSize) {
        SetError(error, "ftx: file is shorter than the header");
        return false;
    }

    ByteReader r(data, size);
    out.width    = r.u32();
    out.height   = r.u32();
    out.hasAlpha = r.u32() != 0;

    if (out.width == 0 || out.height == 0 || out.width > kFtxMaxDimension || out.height > kFtxMaxDimension) {
        SetError(error, "ftx: implausible dimensions " + std::to_string(out.width) + "x" + std::to_string(out.height));
        return false;
    }
    return true;
}

bool ValidateFtxSize(const FtxHeader &header, uint64_t fileSize, std::string *error)
{
    const uint64_t needed = kFtxHeaderSize + FtxBaseLevelBytes(header);
    if (fileSize < needed) {
        SetError(error, "ftx: file holds " + std::to_string(fileSize) + " bytes, top level needs "
                            + std::to_string(needed));
        return false;
    }
    return true;
}

} // namespace fakk
