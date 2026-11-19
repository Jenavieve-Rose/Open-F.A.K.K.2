// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - FAKK2 map (.bsp) header.
//
// Layout facts come from the published Ritual header qcommon/qfiles.h
// (BSP_HEADER "FAKK", BSP_VERSION 12, HEADER_LUMPS 20).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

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

// ---------------------------------------------------------------------------
// Full reader (chunk 2.1). Record layouts are Ritual's qfiles.h; every count
// is checked against the MAX_MAP_* limit of the same header before anything
// is allocated, and every cross-lump index is range-checked.

// Limits from Ritual's qfiles.h and q_shared.h.
constexpr size_t kBspMaxModels       = 0x400;
constexpr size_t kBspMaxBrushes      = 0x8000;
constexpr size_t kBspMaxEntString    = 0x40000;
constexpr size_t kBspMaxShaders      = 0x400;
constexpr size_t kBspMaxAreas        = 0x100;
constexpr size_t kBspMaxFogs         = 0x100;
constexpr size_t kBspMaxPlanes       = 0x20000;
constexpr size_t kBspMaxNodes        = 0x20000;
constexpr size_t kBspMaxBrushSides   = 0x20000;
constexpr size_t kBspMaxLeafs        = 0x20000;
constexpr size_t kBspMaxLeafFaces    = 0x20000;
constexpr size_t kBspMaxLeafBrushes  = 0x40000;
constexpr size_t kBspMaxLighting     = 0x800000;
constexpr size_t kBspMaxLightGrid    = 0x800000;
constexpr size_t kBspMaxVisibility   = 0x200000;
constexpr size_t kBspMaxSphereLights = 0x400;
constexpr size_t kBspMaxDrawSurfs    = 0x20000;
constexpr size_t kBspMaxDrawVerts    = 0x80000;
constexpr size_t kBspMaxDrawIndexes  = 0x80000;
constexpr size_t kBspMaxLightDefs    = kBspMaxDrawSurfs;
// Not in qfiles.h: the entity-light visibility stream is bounded by the same
// budget as the cluster visibility.
constexpr size_t kBspMaxEntLightsVis = kBspMaxVisibility;

constexpr size_t kBspLightmapBytes = 128 * 128 * 3; // LIGHTMAP_WIDTH * LIGHTMAP_HEIGHT * RGB

enum BspSurfaceType : int32_t {
    kSurfBad = 0,
    kSurfPlanar,
    kSurfPatch,
    kSurfTriangleSoup,
    kSurfFlare,
};

struct BspShader {
    std::string name;
    int32_t     surfaceFlags = 0;
    int32_t     contentFlags = 0;
    int32_t     subdivisions = 0;
};

struct BspPlane {
    float normal[3] = {0, 0, 0};
    float dist      = 0;
};

struct BspSurface {
    int32_t shaderNum = 0;
    int32_t fogNum    = -1;
    int32_t surfaceType = kSurfBad;
    int32_t firstVert = 0, numVerts = 0;
    int32_t firstIndex = 0, numIndexes = 0;
    int32_t lightmapNum = -1;
    int32_t lightmapX = 0, lightmapY = 0, lightmapWidth = 0, lightmapHeight = 0;
    float   lightmapOrigin[3]  = {0, 0, 0};
    float   lightmapVecs[3][3] = {};
    int32_t patchWidth = 0, patchHeight = 0;
    float   subdivisions = 0;
};

struct BspDrawVert {
    float   xyz[3]      = {0, 0, 0};
    float   st[2]       = {0, 0};
    float   lightmap[2] = {0, 0};
    float   normal[3]   = {0, 0, 0};
    uint8_t color[4]    = {0, 0, 0, 0};
};

struct BspLeaf {
    int32_t cluster = -1;
    int32_t area    = -1;
    int32_t mins[3] = {0, 0, 0};
    int32_t maxs[3] = {0, 0, 0};
    int32_t firstLeafSurface = 0, numLeafSurfaces = 0;
    int32_t firstLeafBrush = 0, numLeafBrushes = 0;
};

struct BspNode {
    int32_t planeNum    = 0;
    int32_t children[2] = {0, 0}; // negative: -(leaf + 1)
    int32_t mins[3]     = {0, 0, 0};
    int32_t maxs[3]     = {0, 0, 0};
};

struct BspBrushSide {
    int32_t planeNum  = 0;
    int32_t shaderNum = 0;
};

struct BspBrush {
    int32_t firstSide = 0;
    int32_t numSides  = 0;
    int32_t shaderNum = 0;
};

struct BspFog {
    std::string shader;
    int32_t     brushNum    = 0;
    int32_t     visibleSide = -1;
};

struct BspModel {
    float   mins[3] = {0, 0, 0};
    float   maxs[3] = {0, 0, 0};
    int32_t firstSurface = 0, numSurfaces = 0;
    int32_t firstBrush = 0, numBrushes = 0;
};

// mapspherel_t: a light the compiler kept for dynamic entity lighting.
struct BspSphereLight {
    float   origin[3] = {0, 0, 0};
    float   color[3]  = {0, 0, 0};
    float   intensity = 0;
    int32_t leaf      = 0;
    bool    needsTrace = false;
    bool    spotLight  = false;
    float   spotDir[3] = {0, 0, 0};
    float   spotRadiusByDistance = 0;
};

// dlightdef_t: per-surface light emission parameters.
struct BspLightDef {
    int32_t lightIntensity     = 0;
    int32_t lightAngle         = 0;
    int32_t lightmapResolution = 0;
    bool    twoSided    = false;
    bool    lightLinear = false;
    float   lightColor[3] = {0, 0, 0};
    float   lightFalloff = 0;
    float   backsplashFraction = 0;
    float   backsplashDistance = 0;
    float   lightSubdivide = 0;
    bool    autosprite = false;
};

struct BspVisibility {
    int32_t              numClusters  = 0;
    int32_t              clusterBytes = 0;
    std::vector<uint8_t> bits; // numClusters * clusterBytes
};

struct BspMap {
    BspHeader                   header;
    std::vector<BspShader>      shaders;
    std::vector<BspPlane>       planes;
    std::vector<uint8_t>        lightmaps; // numLightmaps() pages of 128x128 RGB
    std::vector<BspSurface>     surfaces;
    std::vector<BspDrawVert>    drawVerts;
    std::vector<int32_t>        drawIndexes;
    std::vector<int32_t>        leafBrushes;
    std::vector<int32_t>        leafSurfaces;
    std::vector<BspLeaf>        leafs;
    std::vector<BspNode>        nodes;
    std::vector<BspBrushSide>   brushSides;
    std::vector<BspBrush>       brushes;
    std::vector<BspFog>         fogs;
    std::vector<BspModel>       models;
    std::string                 entities;
    BspVisibility               visibility;
    std::vector<uint8_t>        lightGrid;
    std::vector<BspSphereLight> entLights;
    std::vector<uint8_t>        entLightsVis;
    std::vector<BspLightDef>    lightDefs;

    size_t numLightmaps() const { return lightmaps.size() / kBspLightmapBytes; }
    // One more than the highest leaf area; areas are 0-based.
    int32_t numAreas() const;
};

// Reads every lump of a whole .bsp file into `out` and validates every index.
bool LoadBsp(const uint8_t *data, size_t size, BspMap &out, std::string *error);

} // namespace fakk
