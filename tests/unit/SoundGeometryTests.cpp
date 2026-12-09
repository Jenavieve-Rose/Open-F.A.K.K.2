// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - the sound geometry of the retail levels (chunk 7.14, T7.14).

#include "TestSupport.h"

#include "../../engine/sound/snd_geometry.h"
#include "fakk/bsp.h"
#include "fakk/gamedata.h"

#include <chrono>
#include <cstdio>

namespace {

constexpr float kCell = 16.0f; // snd_main.cpp's clustering grid

struct Level {
    fakk::BspMap      map;
    snd::Geometry     geometry;
    snd::GeometryStats stats;
    double            ms = 0;
};

bool Build(const fakk::GameData &data, const std::string &name, float cell, Level &out, bool keepDetail = true)
{
    const fakk::PakFile  *pak   = nullptr;
    const fakk::PakEntry *entry = data.find(name, &pak);
    if (!entry || !pak) {
        return false;
    }
    std::vector<uint8_t> bytes;
    std::string          error;
    if (!pak->read(*entry, bytes, &error) || !fakk::LoadBsp(bytes.data(), bytes.size(), out.map, &error)) {
        return false;
    }
    const auto start = std::chrono::steady_clock::now();
    const bool ok    = snd::BuildGeometry(out.map, cell, out.geometry, &out.stats, keepDetail);
    out.ms           = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    return ok;
}

} // namespace

FAKK_TEST(SoundGeometryTests, testMaterialsFollowTheSurfaceTypes)
{
    // surfaceflags.h: CONTENTS_SOLID 1, CONTENTS_WATER 1<<5, CONTENTS_DETAIL 1<<27,
    // CONTENTS_TRANSLUCENT 1<<29; SURF_SKY 1<<2, SURF_NODRAW 1<<7, SURF_TYPE_* 1<<16..22
    XCTAssertEqual(snd::MaterialForShader(0, 1), int(SND_MAT_STONE));
    XCTAssertEqual(snd::MaterialForShader(1 << 16, 1), int(SND_MAT_WOOD));
    XCTAssertEqual(snd::MaterialForShader(1 << 17, 1), int(SND_MAT_METAL));
    XCTAssertEqual(snd::MaterialForShader(1 << 18, 1), int(SND_MAT_STONE));
    XCTAssertEqual(snd::MaterialForShader(1 << 19, 1), int(SND_MAT_DIRT));
    XCTAssertEqual(snd::MaterialForShader(1 << 20, 1), int(SND_MAT_GRILL));
    XCTAssertEqual(snd::MaterialForShader(1 << 21, 1), int(SND_MAT_ORGANIC));
    XCTAssertEqual(snd::MaterialForShader(1 << 22, 1), int(SND_MAT_SQUISHY));
    XCTAssertEqual(snd::MaterialForShader(1 << 16, 1 | (1 << 29)), int(SND_MAT_GLASS));
    XCTAssertEqual(snd::MaterialForShader(1 << 2, 1), -1, "sky");
    XCTAssertEqual(snd::MaterialForShader(1 << 7, 1), -1, "nodraw");
    XCTAssertEqual(snd::MaterialForShader(0, 1 | (1 << 5)), -1, "water");
    XCTAssertEqual(snd::MaterialForShader(0, 1 | (1 << 27), false), -1, "detail, when left out");
    XCTAssertEqual(snd::MaterialForShader(1 << 16, 1 | (1 << 27)), int(SND_MAT_WOOD), "detail kept: roofs, floors");
    XCTAssertEqual(snd::MaterialForShader(0, 0), -1, "not solid: triggers, clips");
}

FAKK_TEST(SoundGeometryTests, testClusteringKeepsAWallAndDropsTrim)
{
    // a map of one 256 x 256 wall and one 2-unit sliver of trim
    fakk::BspMap map;
    map.shaders.push_back({"wall", 0, 1, 0});
    for (float y : {0.0f, 256.0f}) {
        for (float z : {0.0f, 256.0f}) {
            fakk::BspDrawVert v;
            v.xyz[0] = 100;
            v.xyz[1] = y;
            v.xyz[2] = z;
            map.drawVerts.push_back(v);
        }
    }
    for (float d : {0.0f, 2.0f, 0.0f}) {
        fakk::BspDrawVert v;
        v.xyz[0] = 50 + d;
        v.xyz[1] = d == 0 && map.drawVerts.size() == 4 ? 0.0f : 3.0f;
        v.xyz[2] = 7;
        map.drawVerts.push_back(v);
    }
    map.drawIndexes = {0, 1, 2, 2, 1, 3, 0, 1, 2};
    fakk::BspSurface wall;
    wall.surfaceType = fakk::kSurfPlanar;
    wall.firstVert   = 0;
    wall.numVerts    = 4;
    wall.firstIndex  = 0;
    wall.numIndexes  = 9; // the last triangle repeats the first
    fakk::BspSurface trim;
    trim.surfaceType = fakk::kSurfTriangleSoup;
    trim.firstVert   = 4;
    trim.numVerts    = 3;
    trim.firstIndex  = 0;
    trim.numIndexes  = 3;
    map.surfaces = {wall, trim};
    fakk::BspModel world;
    world.numSurfaces = 2;
    map.models.push_back(world);

    snd::Geometry      g;
    snd::GeometryStats st;
    XCTAssertTrue(snd::BuildGeometry(map, kCell, g, &st));
    XCTAssertEqual(g.c.numMeshes, 1);
    XCTAssertEqual(st.trianglesIn, 4);
    XCTAssertEqual(st.trianglesOut, 2, "the wall's two triangles, no repeat, no trim");
}

// T7.14: the large levels' sound geometry is modest and quick to build.
FAKK_TEST(SoundGeometryTests, testLargeLevelsStayModest)
{
    FAKK_REQUIRE_RETAIL_DATA(directory);
    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData(directory, data, &error), "%s", error.c_str());
    for (const char *name : {"maps/homes1.bsp", "maps/towncenter_good.bsp", "maps/cliff1.bsp"}) {
        Level raw, level, structural;
        XCTAssertTrue(Build(data, name, 0, raw), "%s", name);
        XCTAssertTrue(Build(data, name, kCell, structural, false), "%s", name);
        XCTAssertTrue(Build(data, name, kCell, level), "%s", name);
        std::printf("T7.14 %s: %d surfaces kept, %d left out; %d triangles in, %d unclustered, %d at %.0f units "
                    "(%d verts, %d meshes; %d without detail), %.1f ms\n",
                    name, level.stats.surfacesKept, level.stats.surfacesSkipped, level.stats.trianglesIn,
                    raw.stats.trianglesOut, level.stats.trianglesOut, kCell, level.stats.vertsOut, level.stats.meshes,
                    structural.stats.trianglesOut, level.ms);
        XCTAssertGreaterThan(level.stats.trianglesOut, 500, "%s has walls", name);
        XCTAssertLessThan(level.stats.trianglesOut, 40000, "%s stays modest", name);
        XCTAssertLessThan(level.ms, 500.0, "%s builds at level load without a hitch", name);
    }
    // and the largest of every retail level
    int         most = 0;
    std::string largest;
    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &entry : pak->entries()) {
            Level level;
            if (entry.extension() != "bsp" || !Build(data, entry.name, kCell, level)) {
                continue;
            }
            if (level.stats.trianglesOut > most) {
                most    = level.stats.trianglesOut;
                largest = entry.name;
            }
        }
    }
    std::printf("T7.14: the most triangles of any level: %d (%s)\n", most, largest.c_str());
    XCTAssertLessThan(most, 40000);
}
