// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - tr_bspfile.h: a FAKK2 map, parsed and checked by
// engine/formats, copied into the plain arrays the world loader reads.
#include "tr_bspfile.h"

#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <vector>

#include "fakk/bsp.h"

namespace {

// Owns everything an rbspFile_t points at. The rbspFile_t is the first
// member, so the pointer handed out is the pointer freed.
struct Holder {
    rbspFile_t                     file{};
    fakk::BspMap                   map;
    std::vector<rbspShader_t>      shaders;
    std::vector<rbspPlane_t>       planes;
    std::vector<rbspSurface_t>     surfaces;
    std::vector<rbspVert_t>        verts;
    std::vector<rbspLeaf_t>        leafs;
    std::vector<rbspNode_t>        nodes;
    std::vector<rbspBrushSide_t>   brushSides;
    std::vector<rbspBrush_t>       brushes;
    std::vector<rbspFog_t>         fogs;
    std::vector<rbspModel_t>       models;
    std::vector<rbspSphereLight_t> sphereLights;
    std::string                    entities;
};

void CopyName(char (&out)[64], const std::string &in)
{
    std::snprintf(out, sizeof(out), "%s", in.c_str());
}

template <typename T> int Count(const std::vector<T> &v)
{
    return static_cast<int>(v.size()); // fakk::LoadBsp caps every lump far below INT_MAX
}

template <typename T> const T *Data(const std::vector<T> &v)
{
    return v.empty() ? nullptr : v.data();
}

} // namespace

extern "C" rbspFile_t *R_BspFileLoad(const void *data, int size, char *error, int errorSize)
{
    auto fail = [&](const std::string &why) -> rbspFile_t * {
        if (error && errorSize > 0) {
            std::snprintf(error, static_cast<size_t>(errorSize), "%s", why.c_str());
        }
        return nullptr;
    };
    if (!data || size <= 0) {
        return fail("empty file");
    }
    std::unique_ptr<Holder> h(new (std::nothrow) Holder());
    if (!h) {
        return fail("out of memory");
    }
    std::string why;
    if (!fakk::LoadBsp(static_cast<const uint8_t *>(data), static_cast<size_t>(size), h->map, &why)) {
        return fail(why);
    }
    const fakk::BspMap &m = h->map;

    h->shaders.resize(m.shaders.size());
    for (size_t i = 0; i < m.shaders.size(); ++i) {
        CopyName(h->shaders[i].name, m.shaders[i].name);
        h->shaders[i].surfaceFlags = m.shaders[i].surfaceFlags;
        h->shaders[i].contentFlags = m.shaders[i].contentFlags;
        h->shaders[i].subdivisions = m.shaders[i].subdivisions;
    }
    h->planes.resize(m.planes.size());
    for (size_t i = 0; i < m.planes.size(); ++i) {
        std::memcpy(h->planes[i].normal, m.planes[i].normal, sizeof(h->planes[i].normal));
        h->planes[i].dist = m.planes[i].dist;
    }
    h->surfaces.resize(m.surfaces.size());
    for (size_t i = 0; i < m.surfaces.size(); ++i) {
        const fakk::BspSurface &s = m.surfaces[i];
        rbspSurface_t          &o = h->surfaces[i];
        o.shaderNum      = s.shaderNum;
        o.fogNum         = s.fogNum;
        o.surfaceType    = s.surfaceType;
        o.firstVert      = s.firstVert;
        o.numVerts       = s.numVerts;
        o.firstIndex     = s.firstIndex;
        o.numIndexes     = s.numIndexes;
        o.lightmapNum    = s.lightmapNum;
        o.lightmapX      = s.lightmapX;
        o.lightmapY      = s.lightmapY;
        o.lightmapWidth  = s.lightmapWidth;
        o.lightmapHeight = s.lightmapHeight;
        std::memcpy(o.lightmapOrigin, s.lightmapOrigin, sizeof(o.lightmapOrigin));
        std::memcpy(o.lightmapVecs, s.lightmapVecs, sizeof(o.lightmapVecs));
        o.patchWidth   = s.patchWidth;
        o.patchHeight  = s.patchHeight;
        o.subdivisions = s.subdivisions;
    }
    h->verts.resize(m.drawVerts.size());
    for (size_t i = 0; i < m.drawVerts.size(); ++i) {
        const fakk::BspDrawVert &v = m.drawVerts[i];
        rbspVert_t              &o = h->verts[i];
        std::memcpy(o.xyz, v.xyz, sizeof(o.xyz));
        std::memcpy(o.st, v.st, sizeof(o.st));
        std::memcpy(o.lightmap, v.lightmap, sizeof(o.lightmap));
        std::memcpy(o.normal, v.normal, sizeof(o.normal));
        std::memcpy(o.color, v.color, sizeof(o.color));
    }
    h->leafs.resize(m.leafs.size());
    for (size_t i = 0; i < m.leafs.size(); ++i) {
        const fakk::BspLeaf &l = m.leafs[i];
        rbspLeaf_t          &o = h->leafs[i];
        o.cluster = l.cluster;
        o.area    = l.area;
        std::memcpy(o.mins, l.mins, sizeof(o.mins));
        std::memcpy(o.maxs, l.maxs, sizeof(o.maxs));
        o.firstLeafSurface = l.firstLeafSurface;
        o.numLeafSurfaces  = l.numLeafSurfaces;
        o.firstLeafBrush   = l.firstLeafBrush;
        o.numLeafBrushes   = l.numLeafBrushes;
    }
    h->nodes.resize(m.nodes.size());
    for (size_t i = 0; i < m.nodes.size(); ++i) {
        const fakk::BspNode &n = m.nodes[i];
        rbspNode_t          &o = h->nodes[i];
        o.planeNum    = n.planeNum;
        o.children[0] = n.children[0];
        o.children[1] = n.children[1];
        std::memcpy(o.mins, n.mins, sizeof(o.mins));
        std::memcpy(o.maxs, n.maxs, sizeof(o.maxs));
    }
    h->brushSides.resize(m.brushSides.size());
    for (size_t i = 0; i < m.brushSides.size(); ++i) {
        h->brushSides[i].planeNum  = m.brushSides[i].planeNum;
        h->brushSides[i].shaderNum = m.brushSides[i].shaderNum;
    }
    h->brushes.resize(m.brushes.size());
    for (size_t i = 0; i < m.brushes.size(); ++i) {
        h->brushes[i].firstSide = m.brushes[i].firstSide;
        h->brushes[i].numSides  = m.brushes[i].numSides;
        h->brushes[i].shaderNum = m.brushes[i].shaderNum;
    }
    h->fogs.resize(m.fogs.size());
    for (size_t i = 0; i < m.fogs.size(); ++i) {
        CopyName(h->fogs[i].shader, m.fogs[i].shader);
        h->fogs[i].brushNum    = m.fogs[i].brushNum;
        h->fogs[i].visibleSide = m.fogs[i].visibleSide;
    }
    h->models.resize(m.models.size());
    for (size_t i = 0; i < m.models.size(); ++i) {
        const fakk::BspModel &b = m.models[i];
        rbspModel_t          &o = h->models[i];
        std::memcpy(o.mins, b.mins, sizeof(o.mins));
        std::memcpy(o.maxs, b.maxs, sizeof(o.maxs));
        o.firstSurface = b.firstSurface;
        o.numSurfaces  = b.numSurfaces;
        o.firstBrush   = b.firstBrush;
        o.numBrushes   = b.numBrushes;
    }
    h->sphereLights.resize(m.entLights.size());
    for (size_t i = 0; i < m.entLights.size(); ++i) {
        const fakk::BspSphereLight &l = m.entLights[i];
        rbspSphereLight_t          &o = h->sphereLights[i];
        std::memcpy(o.origin, l.origin, sizeof(o.origin));
        std::memcpy(o.color, l.color, sizeof(o.color));
        o.intensity  = l.intensity;
        o.leaf       = l.leaf;
        o.needsTrace = l.needsTrace ? 1 : 0;
        o.spotLight  = l.spotLight ? 1 : 0;
        std::memcpy(o.spotDir, l.spotDir, sizeof(o.spotDir));
        o.spotRadiusByDistance = l.spotRadiusByDistance;
    }
    // The entity lump need not end in a NUL; the string here always does.
    h->entities.assign(m.entities.c_str());

    rbspFile_t &f = h->file;
    f.numShaders = Count(h->shaders);           f.shaders = Data(h->shaders);
    f.numPlanes = Count(h->planes);             f.planes = Data(h->planes);
    f.numLightmaps = static_cast<int>(m.numLightmaps());
    f.lightmaps = m.lightmaps.empty() ? nullptr : m.lightmaps.data();
    f.numSurfaces = Count(h->surfaces);         f.surfaces = Data(h->surfaces);
    f.numVerts = Count(h->verts);               f.verts = Data(h->verts);
    f.numIndexes = Count(m.drawIndexes);        f.indexes = Data(m.drawIndexes);
    f.numLeafSurfaces = Count(m.leafSurfaces);  f.leafSurfaces = Data(m.leafSurfaces);
    f.numLeafs = Count(h->leafs);               f.leafs = Data(h->leafs);
    f.numNodes = Count(h->nodes);               f.nodes = Data(h->nodes);
    f.numBrushSides = Count(h->brushSides);     f.brushSides = Data(h->brushSides);
    f.numBrushes = Count(h->brushes);           f.brushes = Data(h->brushes);
    f.numFogs = Count(h->fogs);                 f.fogs = Data(h->fogs);
    f.numModels = Count(h->models);             f.models = Data(h->models);
    f.entityStringLength = static_cast<int>(h->entities.size());
    f.entityString = h->entities.c_str();
    f.numClusters = m.visibility.numClusters;
    f.clusterBytes = m.visibility.clusterBytes;
    f.vis = m.visibility.bits.empty() ? nullptr : m.visibility.bits.data();
    f.lightGridBytes = Count(m.lightGrid);      f.lightGrid = Data(m.lightGrid);
    f.numSphereLights = Count(h->sphereLights); f.sphereLights = Data(h->sphereLights);
    f.entLightsVisBytes = Count(m.entLightsVis); f.entLightsVis = Data(m.entLightsVis);
    f.checksum = m.header.checksum;
    return &h.release()->file;
}

extern "C" void R_BspFileFree(rbspFile_t *file)
{
    // file is the first member of a Holder (R_BspFileLoad)
    delete reinterpret_cast<Holder *>(file);
}
