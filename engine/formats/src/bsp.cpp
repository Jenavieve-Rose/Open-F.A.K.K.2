// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - FAKK2 map (.bsp) header.

#include "fakk/bsp.h"

#include "fakk/bytes.h"

namespace fakk {

namespace {

struct LumpInfo {
    const char *name;
    size_t      recordSize;
};

// Record sizes follow the on-disk structures in Ritual's qfiles.h:
//   dshader_t    char[64] + 3 * int                     = 76
//   dplane_t     4 * float                              = 16
//   dsurface_t   12 * int + 12 * float + 2 * int + float = 108
//   drawVert_t   10 * float + 4 * byte                  = 44
//   dleaf_t      12 * int                               = 48
//   dnode_t      9 * int                                = 36
//   dbrushside_t 2 * int                                = 8
//   dbrush_t     3 * int                                = 12
//   dfog_t       char[64] + 2 * int                     = 72
//   dmodel_t     6 * float + 4 * int                    = 40
//   dlightdef_t  13 * 4-byte fields                     = 52
//   mapspherel_t 14 * 4-byte fields                     = 56 (entlights)
const LumpInfo kLumps[kBspLumpCount] = {
    {"shaders",       76 },
    {"planes",        16 },
    {"lightmaps",     1  },
    {"surfaces",      108},
    {"drawverts",     44 },
    {"drawindexes",   4  },
    {"leafbrushes",   4  },
    {"leafsurfaces",  4  },
    {"leafs",         48 },
    {"nodes",         36 },
    {"brushsides",    8  },
    {"brushes",       12 },
    {"fogs",          72 },
    {"models",        40 },
    {"entities",      1  },
    {"visibility",    1  },
    {"lightgrid",     1  },
    {"entlights",     56 },
    {"entlightsvis",  1  },
    {"lightdefs",     52 },
};

void SetError(std::string *error, const std::string &message)
{
    if (error) {
        *error = message;
    }
}

} // namespace

const char *BspLumpName(int lump)
{
    return (lump >= 0 && lump < kBspLumpCount) ? kLumps[lump].name : "invalid";
}

size_t BspLumpRecordSize(int lump)
{
    return (lump >= 0 && lump < kBspLumpCount) ? kLumps[lump].recordSize : 0;
}

bool ParseBspHeader(const uint8_t *data, size_t size, BspHeader &out, std::string *error)
{
    if (data == nullptr || size < kBspHeaderSize) {
        SetError(error, "bsp: file is shorter than the header");
        return false;
    }

    ByteReader r(data, size);
    out.ident    = r.u32();
    out.version  = r.i32();
    out.checksum = r.u32();
    for (BspLump &lump : out.lumps) {
        lump.offset = r.u32();
        lump.length = r.u32();
    }

    if (out.ident != kBspIdent) {
        SetError(error, "bsp: wrong ident (expected FAKK)");
        return false;
    }
    if (out.version != kBspVersion) {
        SetError(error, "bsp: wrong version " + std::to_string(out.version) + " (expected "
                            + std::to_string(kBspVersion) + ")");
        return false;
    }
    return true;
}

bool ValidateBspLumps(const BspHeader &header, uint64_t fileSize, std::string *error)
{
    for (int i = 0; i < kBspLumpCount; ++i) {
        const BspLump &lump = header.lumps[i];
        if (lump.length == 0) {
            continue;
        }
        const uint64_t end = static_cast<uint64_t>(lump.offset) + lump.length;
        if (lump.offset < kBspHeaderSize || end > fileSize) {
            SetError(error, std::string("bsp: lump '") + kLumps[i].name + "' is out of range");
            return false;
        }
        if (lump.length % kLumps[i].recordSize != 0) {
            SetError(error, std::string("bsp: lump '") + kLumps[i].name + "' has length "
                                + std::to_string(lump.length) + ", not a multiple of "
                                + std::to_string(kLumps[i].recordSize));
            return false;
        }
    }
    return true;
}

} // namespace fakk

// ---------------------------------------------------------------------------
// Full reader

#include "util.h"

namespace fakk {

namespace {

using detail::IndexOk;
using detail::RangeOk;

class LumpLoader {
public:
    LumpLoader(const uint8_t *data, const BspHeader &header, std::string *error)
        : data_(data), header_(header), error_(error)
    {
    }

    // Record count of a lump, checked against `limit`. -1 on failure.
    int64_t count(int lump, size_t limit)
    {
        const size_t n = header_.lumps[lump].length / kLumps[lump].recordSize;
        if (n > limit) {
            return fail(std::string(kLumps[lump].name) + " count " + std::to_string(n) + " exceeds the limit "
                        + std::to_string(limit));
        }
        return static_cast<int64_t>(n);
    }

    ByteReader reader(int lump) const
    {
        const BspLump &l = header_.lumps[lump];
        return ByteReader(data_ + l.offset, l.length);
    }

    int64_t fail(const std::string &message)
    {
        detail::SetError(error_, "bsp: " + message);
        return -1;
    }

    bool bad(const std::string &message)
    {
        fail(message);
        return false;
    }

private:
    const uint8_t   *data_;
    const BspHeader &header_;
    std::string     *error_;
};

void ReadVec(ByteReader &r, float (&v)[3])
{
    v[0] = r.f32();
    v[1] = r.f32();
    v[2] = r.f32();
}

void ReadIVec(ByteReader &r, int32_t (&v)[3])
{
    v[0] = r.i32();
    v[1] = r.i32();
    v[2] = r.i32();
}

std::string At(const char *what, size_t i) { return std::string(what) + " " + std::to_string(i); }

} // namespace

int32_t BspMap::numAreas() const
{
    int32_t highest = -1;
    for (const BspLeaf &leaf : leafs) {
        highest = leaf.area > highest ? leaf.area : highest;
    }
    return highest + 1;
}

bool LoadBsp(const uint8_t *data, size_t size, BspMap &out, std::string *error)
{
    out = BspMap();
    if (!ParseBspHeader(data, size, out.header, error) || !ValidateBspLumps(out.header, size, error)) {
        return false;
    }
    LumpLoader L(data, out.header, error);

    // Byte-stream lumps first: they bound nothing but are bounded themselves.
    struct Stream {
        int                   lump;
        size_t                limit;
        std::vector<uint8_t> *dst;
    };
    for (const Stream &s : {Stream{kLumpLightmaps, kBspMaxLighting, &out.lightmaps},
                            Stream{kLumpLightGrid, kBspMaxLightGrid, &out.lightGrid},
                            Stream{kLumpEntLightsVis, kBspMaxEntLightsVis, &out.entLightsVis}}) {
        if (L.count(s.lump, s.limit) < 0) {
            return false;
        }
        ByteReader r = L.reader(s.lump);
        s.dst->resize(r.size());
        r.bytes(s.dst->data(), r.size());
    }
    if (out.lightmaps.size() % kBspLightmapBytes != 0) {
        return L.bad("lightmaps lump is not a whole number of 128x128 pages");
    }

    // Entities: one NUL-terminated string.
    {
        if (L.count(kLumpEntities, kBspMaxEntString) < 0) {
            return false;
        }
        ByteReader  r = L.reader(kLumpEntities);
        std::string text(r.size(), '\0');
        r.bytes(text.data(), r.size());
        const size_t nul = text.find('\0');
        if (nul != std::string::npos) {
            text.resize(nul);
        }
        out.entities = std::move(text);
    }

    // Shaders.
    {
        const int64_t n = L.count(kLumpShaders, kBspMaxShaders);
        if (n < 0) {
            return false;
        }
        ByteReader r = L.reader(kLumpShaders);
        out.shaders.resize(static_cast<size_t>(n));
        for (size_t i = 0; i < out.shaders.size(); ++i) {
            BspShader &s = out.shaders[i];
            if (!detail::ReadFixedString(r, 64, s.name)) {
                return L.bad(At("shader", i) + " name is not terminated");
            }
            s.surfaceFlags = r.i32();
            s.contentFlags = r.i32();
            s.subdivisions = r.i32();
        }
    }
    const int64_t numShaders = static_cast<int64_t>(out.shaders.size());

    // Planes.
    {
        const int64_t n = L.count(kLumpPlanes, kBspMaxPlanes);
        if (n < 0) {
            return false;
        }
        ByteReader r = L.reader(kLumpPlanes);
        out.planes.resize(static_cast<size_t>(n));
        for (BspPlane &p : out.planes) {
            ReadVec(r, p.normal);
            p.dist = r.f32();
        }
    }
    const int64_t numPlanes = static_cast<int64_t>(out.planes.size());

    // Draw vertices and indexes.
    {
        const int64_t n = L.count(kLumpDrawVerts, kBspMaxDrawVerts);
        if (n < 0) {
            return false;
        }
        ByteReader r = L.reader(kLumpDrawVerts);
        out.drawVerts.resize(static_cast<size_t>(n));
        for (BspDrawVert &v : out.drawVerts) {
            ReadVec(r, v.xyz);
            v.st[0]       = r.f32();
            v.st[1]       = r.f32();
            v.lightmap[0] = r.f32();
            v.lightmap[1] = r.f32();
            ReadVec(r, v.normal);
            r.bytes(v.color, 4);
        }
    }
    {
        const int64_t n = L.count(kLumpDrawIndexes, kBspMaxDrawIndexes);
        if (n < 0) {
            return false;
        }
        ByteReader r = L.reader(kLumpDrawIndexes);
        out.drawIndexes.resize(static_cast<size_t>(n));
        for (int32_t &i : out.drawIndexes) {
            i = r.i32();
        }
    }

    // Brush sides and brushes.
    {
        const int64_t n = L.count(kLumpBrushSides, kBspMaxBrushSides);
        if (n < 0) {
            return false;
        }
        ByteReader r = L.reader(kLumpBrushSides);
        out.brushSides.resize(static_cast<size_t>(n));
        for (size_t i = 0; i < out.brushSides.size(); ++i) {
            BspBrushSide &s = out.brushSides[i];
            s.planeNum      = r.i32();
            s.shaderNum     = r.i32();
            if (!IndexOk(s.planeNum, numPlanes) || !IndexOk(s.shaderNum, numShaders)) {
                return L.bad(At("brush side", i) + " has a plane or shader out of range");
            }
        }
    }
    {
        const int64_t n = L.count(kLumpBrushes, kBspMaxBrushes);
        if (n < 0) {
            return false;
        }
        ByteReader r = L.reader(kLumpBrushes);
        out.brushes.resize(static_cast<size_t>(n));
        for (size_t i = 0; i < out.brushes.size(); ++i) {
            BspBrush &b = out.brushes[i];
            b.firstSide = r.i32();
            b.numSides  = r.i32();
            b.shaderNum = r.i32();
            if (!RangeOk(b.firstSide, b.numSides, static_cast<int64_t>(out.brushSides.size()))
                || !IndexOk(b.shaderNum, numShaders)) {
                return L.bad(At("brush", i) + " has sides or a shader out of range");
            }
        }
    }
    const int64_t numBrushes = static_cast<int64_t>(out.brushes.size());

    // Fogs.
    {
        const int64_t n = L.count(kLumpFogs, kBspMaxFogs);
        if (n < 0) {
            return false;
        }
        ByteReader r = L.reader(kLumpFogs);
        out.fogs.resize(static_cast<size_t>(n));
        for (size_t i = 0; i < out.fogs.size(); ++i) {
            BspFog &f = out.fogs[i];
            if (!detail::ReadFixedString(r, 64, f.shader)) {
                return L.bad(At("fog", i) + " shader name is not terminated");
            }
            f.brushNum    = r.i32();
            f.visibleSide = r.i32();
            if (!IndexOk(f.brushNum, numBrushes)) {
                return L.bad(At("fog", i) + " brush out of range");
            }
            if (f.visibleSide != -1 && !IndexOk(f.visibleSide, out.brushes[static_cast<size_t>(f.brushNum)].numSides)) {
                return L.bad(At("fog", i) + " visible side out of range");
            }
        }
    }
    const int64_t numFogs = static_cast<int64_t>(out.fogs.size());

    // Surfaces.
    {
        const int64_t n = L.count(kLumpSurfaces, kBspMaxDrawSurfs);
        if (n < 0) {
            return false;
        }
        ByteReader    r            = L.reader(kLumpSurfaces);
        const int64_t numVerts     = static_cast<int64_t>(out.drawVerts.size());
        const int64_t numIndexes   = static_cast<int64_t>(out.drawIndexes.size());
        const int64_t numLightmaps = static_cast<int64_t>(out.numLightmaps());
        out.surfaces.resize(static_cast<size_t>(n));
        for (size_t i = 0; i < out.surfaces.size(); ++i) {
            BspSurface &s = out.surfaces[i];
            s.shaderNum   = r.i32();
            s.fogNum      = r.i32();
            s.surfaceType = r.i32();
            s.firstVert   = r.i32();
            s.numVerts    = r.i32();
            s.firstIndex  = r.i32();
            s.numIndexes  = r.i32();
            s.lightmapNum = r.i32();
            s.lightmapX   = r.i32();
            s.lightmapY   = r.i32();
            s.lightmapWidth  = r.i32();
            s.lightmapHeight = r.i32();
            ReadVec(r, s.lightmapOrigin);
            for (auto &v : s.lightmapVecs) {
                ReadVec(r, v);
            }
            s.patchWidth   = r.i32();
            s.patchHeight  = r.i32();
            s.subdivisions = r.f32();

            const std::string where = At("surface", i);
            if (!IndexOk(s.shaderNum, numShaders)) {
                return L.bad(where + " shader out of range");
            }
            if (s.fogNum != -1 && !IndexOk(s.fogNum, numFogs)) {
                return L.bad(where + " fog out of range");
            }
            if (s.surfaceType < kSurfPlanar || s.surfaceType > kSurfFlare) {
                return L.bad(where + " has unknown type " + std::to_string(s.surfaceType));
            }
            if (!RangeOk(s.firstVert, s.numVerts, numVerts) || !RangeOk(s.firstIndex, s.numIndexes, numIndexes)) {
                return L.bad(where + " vertices or indexes out of range");
            }
            if (s.lightmapNum < -1 || s.lightmapNum >= numLightmaps) {
                return L.bad(where + " lightmap out of range");
            }
            if (s.surfaceType == kSurfPatch
                && (s.patchWidth < 1 || s.patchHeight < 1
                    || static_cast<int64_t>(s.patchWidth) * s.patchHeight != s.numVerts)) {
                return L.bad(where + " patch size does not match its vertex count");
            }
            for (int32_t k = 0; k < s.numIndexes; ++k) {
                if (!IndexOk(out.drawIndexes[static_cast<size_t>(s.firstIndex + k)], s.numVerts)) {
                    return L.bad(where + " index points outside its vertices");
                }
            }
        }
    }
    const int64_t numSurfaces = static_cast<int64_t>(out.surfaces.size());

    // Leaf lists.
    {
        const int64_t n = L.count(kLumpLeafSurfaces, kBspMaxLeafFaces);
        if (n < 0) {
            return false;
        }
        ByteReader r = L.reader(kLumpLeafSurfaces);
        out.leafSurfaces.resize(static_cast<size_t>(n));
        for (int32_t &s : out.leafSurfaces) {
            s = r.i32();
            if (!IndexOk(s, numSurfaces)) {
                return L.bad("leaf surface out of range");
            }
        }
    }
    {
        const int64_t n = L.count(kLumpLeafBrushes, kBspMaxLeafBrushes);
        if (n < 0) {
            return false;
        }
        ByteReader r = L.reader(kLumpLeafBrushes);
        out.leafBrushes.resize(static_cast<size_t>(n));
        for (int32_t &b : out.leafBrushes) {
            b = r.i32();
            if (!IndexOk(b, numBrushes)) {
                return L.bad("leaf brush out of range");
            }
        }
    }

    // Visibility: two ints, then numClusters rows of clusterBytes.
    {
        if (L.count(kLumpVisibility, kBspMaxVisibility) < 0) {
            return false;
        }
        ByteReader r = L.reader(kLumpVisibility);
        if (r.size() > 0) {
            out.visibility.numClusters  = r.i32();
            out.visibility.clusterBytes = r.i32();
            const int64_t clusters = out.visibility.numClusters;
            const int64_t bytes    = out.visibility.clusterBytes;
            if (!r.ok() || clusters < 0 || bytes < (clusters + 7) / 8
                || clusters * bytes != static_cast<int64_t>(r.remaining())) {
                return L.bad("visibility header does not match the lump size");
            }
            out.visibility.bits.resize(r.remaining());
            r.bytes(out.visibility.bits.data(), out.visibility.bits.size());
        }
    }

    // Leafs.
    {
        const int64_t n = L.count(kLumpLeafs, kBspMaxLeafs);
        if (n < 0) {
            return false;
        }
        ByteReader r = L.reader(kLumpLeafs);
        out.leafs.resize(static_cast<size_t>(n));
        for (size_t i = 0; i < out.leafs.size(); ++i) {
            BspLeaf &l = out.leafs[i];
            l.cluster  = r.i32();
            l.area     = r.i32();
            ReadIVec(r, l.mins);
            ReadIVec(r, l.maxs);
            l.firstLeafSurface = r.i32();
            l.numLeafSurfaces  = r.i32();
            l.firstLeafBrush   = r.i32();
            l.numLeafBrushes   = r.i32();
            const std::string where = At("leaf", i);
            if (l.cluster != -1 && !IndexOk(l.cluster, out.visibility.numClusters)) {
                return L.bad(where + " cluster out of range");
            }
            if (l.area != -1 && !IndexOk(l.area, static_cast<int64_t>(kBspMaxAreas))) {
                return L.bad(where + " area out of range");
            }
            if (!RangeOk(l.firstLeafSurface, l.numLeafSurfaces, static_cast<int64_t>(out.leafSurfaces.size()))
                || !RangeOk(l.firstLeafBrush, l.numLeafBrushes, static_cast<int64_t>(out.leafBrushes.size()))) {
                return L.bad(where + " surface or brush list out of range");
            }
        }
    }
    const int64_t numLeafs = static_cast<int64_t>(out.leafs.size());

    // Nodes.
    {
        const int64_t n = L.count(kLumpNodes, kBspMaxNodes);
        if (n < 0) {
            return false;
        }
        ByteReader r = L.reader(kLumpNodes);
        out.nodes.resize(static_cast<size_t>(n));
        for (size_t i = 0; i < out.nodes.size(); ++i) {
            BspNode &node = out.nodes[i];
            node.planeNum = r.i32();
            node.children[0] = r.i32();
            node.children[1] = r.i32();
            ReadIVec(r, node.mins);
            ReadIVec(r, node.maxs);
            if (!IndexOk(node.planeNum, numPlanes)) {
                return L.bad(At("node", i) + " plane out of range");
            }
            for (int32_t child : node.children) {
                const bool ok = child >= 0 ? IndexOk(child, n) : IndexOk(-static_cast<int64_t>(child) - 1, numLeafs);
                if (!ok) {
                    return L.bad(At("node", i) + " child out of range");
                }
            }
        }
    }

    // Models. Model 0 is the world.
    {
        const int64_t n = L.count(kLumpModels, kBspMaxModels);
        if (n < 0) {
            return false;
        }
        if (n == 0) {
            return L.bad("no world model");
        }
        ByteReader r = L.reader(kLumpModels);
        out.models.resize(static_cast<size_t>(n));
        for (size_t i = 0; i < out.models.size(); ++i) {
            BspModel &m = out.models[i];
            ReadVec(r, m.mins);
            ReadVec(r, m.maxs);
            m.firstSurface = r.i32();
            m.numSurfaces  = r.i32();
            m.firstBrush   = r.i32();
            m.numBrushes   = r.i32();
            if (!RangeOk(m.firstSurface, m.numSurfaces, numSurfaces) || !RangeOk(m.firstBrush, m.numBrushes, numBrushes)) {
                return L.bad(At("model", i) + " surfaces or brushes out of range");
            }
        }
    }

    // Entity sphere lights.
    {
        const int64_t n = L.count(kLumpEntLights, kBspMaxSphereLights);
        if (n < 0) {
            return false;
        }
        ByteReader r = L.reader(kLumpEntLights);
        out.entLights.resize(static_cast<size_t>(n));
        for (size_t i = 0; i < out.entLights.size(); ++i) {
            BspSphereLight &l = out.entLights[i];
            ReadVec(r, l.origin);
            ReadVec(r, l.color);
            l.intensity  = r.f32();
            l.leaf       = r.i32();
            l.needsTrace = r.i32() != 0;
            l.spotLight  = r.i32() != 0;
            ReadVec(r, l.spotDir);
            l.spotRadiusByDistance = r.f32();
            if (!IndexOk(l.leaf, numLeafs)) {
                return L.bad(At("entity light", i) + " leaf out of range");
            }
        }
    }

    // Light definitions.
    {
        const int64_t n = L.count(kLumpLightDefs, kBspMaxLightDefs);
        if (n < 0) {
            return false;
        }
        ByteReader r = L.reader(kLumpLightDefs);
        out.lightDefs.resize(static_cast<size_t>(n));
        for (BspLightDef &d : out.lightDefs) {
            d.lightIntensity     = r.i32();
            d.lightAngle         = r.i32();
            d.lightmapResolution = r.i32();
            d.twoSided           = r.i32() != 0;
            d.lightLinear        = r.i32() != 0;
            ReadVec(r, d.lightColor);
            d.lightFalloff       = r.f32();
            d.backsplashFraction = r.f32();
            d.backsplashDistance = r.f32();
            d.lightSubdivide     = r.f32();
            d.autosprite         = r.i32() != 0;
        }
    }

    return true;
}

} // namespace fakk
