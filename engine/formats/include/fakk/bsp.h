// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - FAKK2 map (.bsp) header.
//
// Layout facts come from the published Ritual header qcommon/qfiles.h
// (BSP_HEADER "FAKK", BSP_VERSION 12, HEADER_LUMPS 20).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace fakk {

constexpr uint32_t kBspIdent      = 0x4B4B4146u; // "FAKK", little-endian
constexpr int32_t  kBspVersion    = 12;
constexpr size_t   kBspHeaderSize = 12 + 20 * 8;

enum BspLumpId : int {
    kLumpShaders = 0,
    kLumpPlanes,
    kLumpLightmaps,
    kLumpSurfaces,
    kLumpDrawVerts,
    kLumpDrawIndexes,
    kLumpLeafBrushes,
    kLumpLeafSurfaces,
    kLumpLeafs,
    kLumpNodes,
    kLumpBrushSides,
    kLumpBrushes,
    kLumpFogs,
    kLumpModels,
    kLumpEntities,
    kLumpVisibility,
    kLumpLightGrid,
    kLumpEntLights,
    kLumpEntLightsVis,
    kLumpLightDefs,
    kBspLumpCount
};

struct BspLump {
    uint32_t offset = 0;
    uint32_t length = 0;
};

struct BspHeader {
    uint32_t ident    = 0;
    int32_t  version  = 0;
    uint32_t checksum = 0;
    BspLump  lumps[kBspLumpCount];
};

// Human-readable lump name for diagnostics.
const char *BspLumpName(int lump);

// Size in bytes of one record in a lump, or 1 for byte-stream lumps and lumps
// whose record layout is not fixed by the published headers.
size_t BspLumpRecordSize(int lump);

// Parses the fixed header. Fails on short input, wrong ident or wrong version.
bool ParseBspHeader(const uint8_t *data, size_t size, BspHeader &out, std::string *error);

// Checks every lump lies inside a file of `fileSize` bytes, does not overlap
// the header, and has a length that is a whole number of records.
bool ValidateBspLumps(const BspHeader &header, uint64_t fileSize, std::string *error);

} // namespace fakk
