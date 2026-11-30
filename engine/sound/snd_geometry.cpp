// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - a level's walls for the sound back ends (chunk 7.14).
// See snd_geometry.h.

#include "snd_geometry.h"

#include <cmath>
#include <cstring>
#include <unordered_map>
#include <unordered_set>

namespace snd {

namespace {

// surfaceflags.h (game/shared), the same values the compiler wrote
constexpr int32_t kContentsSolid       = 1 << 0;
constexpr int32_t kContentsLava        = 1 << 3;
constexpr int32_t kContentsSlime       = 1 << 4;
constexpr int32_t kContentsWater       = 1 << 5;
constexpr int32_t kContentsFog         = 1 << 6;
constexpr int32_t kContentsDetail      = 1 << 27;
constexpr int32_t kContentsTranslucent = 1 << 29;

constexpr int32_t kSurfSky      = 1 << 2;
constexpr int32_t kSurfNoDraw   = 1 << 7;
constexpr int32_t kSurfNonSolid = 1 << 14;
constexpr int32_t kSurfWood     = 1 << 16;
constexpr int32_t kSurfMetal    = 1 << 17;
constexpr int32_t kSurfRock     = 1 << 18;
constexpr int32_t kSurfDirt     = 1 << 19;
constexpr int32_t kSurfGrill    = 1 << 20;
constexpr int32_t kSurfOrganic  = 1 << 21;
constexpr int32_t kSurfSquishy  = 1 << 22;

struct Builder {
    float                                 cell;
    GeometryMesh                         &mesh;
    std::unordered_map<uint64_t, int32_t> vertexAt;   // cluster key -> vertex
    std::unordered_set<uint64_t>          triangles;  // sorted corner triple
    int                                   in = 0;

    int32_t vertex(const float *xyz)
    {
        float p[3];
        for (int i = 0; i < 3; ++i) {
            p[i] = cell > 0 ? std::round(xyz[i] / cell) * cell : xyz[i];
        }
        // 21 bits a coordinate: the map's +-65536 units at a 1/16 unit grid
        // are past what the clustering ever keeps apart
        uint64_t key = 0;
        for (int i = 0; i < 3; ++i) {
            const int64_t q = static_cast<int64_t>(std::llround(p[i] * 8.0f)) & 0x1FFFFF;
            key             = (key << 21) | static_cast<uint64_t>(q);
        }
        auto it = vertexAt.find(key);
        if (it != vertexAt.end()) {
            return it->second;
        }
        const int32_t n = static_cast<int32_t>(mesh.verts.size() / 3);
        mesh.verts.insert(mesh.verts.end(), p, p + 3);
        vertexAt.emplace(key, n);
        return n;
    }

    void triangle(const float *a, const float *b, const float *c, int material)
    {
        ++in;
        const int32_t i = vertex(a), j = vertex(b), k = vertex(c);
        if (i == j || j == k || i == k) {
            return; // folded away
        }
        // the same three corners in either winding: one is enough, the
        // occluder is two-sided
        int32_t s[3] = {i, j, k};
        if (s[0] > s[1]) std::swap(s[0], s[1]);
        if (s[1] > s[2]) std::swap(s[1], s[2]);
        if (s[0] > s[1]) std::swap(s[0], s[1]);
        const uint64_t key = (uint64_t(uint32_t(s[0])) << 42) ^ (uint64_t(uint32_t(s[1])) << 21) ^ uint64_t(uint32_t(s[2]));
        if (!triangles.insert(key).second) {
            return;
        }
        // a sliver whose corners line up after snapping
        const float *p = &mesh.verts[size_t(i) * 3], *q = &mesh.verts[size_t(j) * 3], *r = &mesh.verts[size_t(k) * 3];
        const float  u[3] = {q[0] - p[0], q[1] - p[1], q[2] - p[2]};
        const float  v[3] = {r[0] - p[0], r[1] - p[1], r[2] - p[2]};
        const float  n[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
        if (n[0] * n[0] + n[1] * n[1] + n[2] * n[2] < 1e-6f) {
            return;
        }
        mesh.indexes.push_back(i);
        mesh.indexes.push_back(j);
        mesh.indexes.push_back(k);
        mesh.materials.push_back(static_cast<uint8_t>(material));
    }
};

// One draw surface into the builder.
void AddSurface(const fakk::BspMap &map, const fakk::BspSurface &s, int material, Builder &b)
{
    const auto vert = [&](int i) -> const float * { return map.drawVerts[size_t(s.firstVert + i)].xyz; };
    switch (s.surfaceType) {
    case fakk::kSurfPlanar:
    case fakk::kSurfTriangleSoup:
        for (int i = 0; i + 2 < s.numIndexes; i += 3) {
            const int32_t *idx = &map.drawIndexes[size_t(s.firstIndex + i)];
            if (idx[0] < 0 || idx[1] < 0 || idx[2] < 0 || idx[0] >= s.numVerts || idx[1] >= s.numVerts ||
                idx[2] >= s.numVerts) {
                continue;
            }
            b.triangle(vert(idx[0]), vert(idx[1]), vert(idx[2]), material);
        }
        break;
    case fakk::kSurfPatch: {
        // the control grid: it hugs the curve to within a few units, which
        // the clustering rounds off anyway
        const int w = s.patchWidth, h = s.patchHeight;
        if (w < 2 || h < 2 || w * h > s.numVerts) {
            break;
        }
        for (int y = 0; y + 1 < h; ++y) {
            for (int x = 0; x + 1 < w; ++x) {
                const int a = y * w + x, c = a + w;
                b.triangle(vert(a), vert(c), vert(a + 1), material);
                b.triangle(vert(a + 1), vert(c), vert(c + 1), material);
            }
        }
        break;
    }
    default:
        break; // flares and bad surfaces
    }
}

} // namespace

void Geometry::link()
{
    views.resize(meshes.size());
    for (size_t i = 0; i < meshes.size(); ++i) {
        const GeometryMesh &m = meshes[i];
        sndGeometryMesh_t  &v = views[i];
        v.submodel            = m.submodel;
        v.numVerts            = int(m.verts.size() / 3);
        v.verts               = m.verts.data();
        v.numTriangles        = int(m.materials.size());
        v.indexes             = m.indexes.data();
        v.materials           = m.materials.data();
    }
    c.numMeshes = int(views.size());
    c.meshes    = views.data();
}

int MaterialForShader(int32_t surfaceFlags, int32_t contentFlags, bool keepDetail)
{
    if (surfaceFlags & (kSurfSky | kSurfNoDraw | kSurfNonSolid)) {
        return -1;
    }
    if (contentFlags & (kContentsWater | kContentsSlime | kContentsLava | kContentsFog)) {
        return -1;
    }
    if (!keepDetail && (contentFlags & kContentsDetail)) {
        return -1;
    }
    if (!(contentFlags & kContentsSolid)) {
        return -1; // triggers, clips, foliage
    }
    if (contentFlags & kContentsTranslucent) {
        return SND_MAT_GLASS;
    }
    // the first type named wins, in surfaceflags.h's order
    if (surfaceFlags & kSurfWood) return SND_MAT_WOOD;
    if (surfaceFlags & kSurfMetal) return SND_MAT_METAL;
    if (surfaceFlags & kSurfRock) return SND_MAT_STONE;
    if (surfaceFlags & kSurfDirt) return SND_MAT_DIRT;
    if (surfaceFlags & kSurfGrill) return SND_MAT_GRILL;
    if (surfaceFlags & kSurfOrganic) return SND_MAT_ORGANIC;
    if (surfaceFlags & kSurfSquishy) return SND_MAT_SQUISHY;
    return SND_MAT_STONE;
}

bool BuildGeometry(const fakk::BspMap &map, float cell, Geometry &out, GeometryStats *stats, bool keepDetail)
{
    out = Geometry{};
    GeometryStats st;
    if (map.models.empty()) {
        return false;
    }
    std::vector<int> materialOf(map.shaders.size());
    for (size_t i = 0; i < map.shaders.size(); ++i) {
        materialOf[i] = MaterialForShader(map.shaders[i].surfaceFlags, map.shaders[i].contentFlags, keepDetail);
    }
    out.meshes.reserve(map.models.size());
    for (size_t m = 0; m < map.models.size(); ++m) {
        const fakk::BspModel &model = map.models[m];
        GeometryMesh          mesh;
        mesh.submodel = int(m);
        Builder b{cell, mesh, {}, {}, 0};
        for (int i = 0; i < model.numSurfaces; ++i) {
            const size_t si = size_t(model.firstSurface + i);
            if (si >= map.surfaces.size()) {
                break;
            }
            const fakk::BspSurface &s = map.surfaces[si];
            const int material =
                s.shaderNum >= 0 && size_t(s.shaderNum) < materialOf.size() ? materialOf[size_t(s.shaderNum)] : -1;
            if (material < 0) {
                ++st.surfacesSkipped;
                continue;
            }
            ++st.surfacesKept;
            AddSurface(map, s, material, b);
        }
        st.trianglesIn += b.in;
        if (!mesh.materials.empty()) {
            st.trianglesOut += int(mesh.materials.size());
            st.vertsOut += int(mesh.verts.size() / 3);
            out.meshes.push_back(std::move(mesh));
        }
    }
    st.meshes = int(out.meshes.size());
    out.link();
    if (stats) {
        *stats = st;
    }
    return true;
}

} // namespace snd
