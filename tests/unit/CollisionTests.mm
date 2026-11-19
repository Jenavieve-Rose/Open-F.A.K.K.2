// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - collision on FAKK2 (version 12) maps. (Suite T2, test T2.2)
//
// Three independent checks of the engine's clip model (engine/qcommon/cm_*):
//
//  1. Hand-checked traces in letterbox.bsp, a sealed 512 x 512 x 256 room whose
//     brush coordinates are read straight from Ritual's letterbox.map.
//  2. 1,000 seeded traces per example map compared with a brute-force tracer
//     that tests every world brush, loaded by engine/formats instead of the
//     engine. It shares no code with cm_trace.c's tree walk, so a wrong node,
//     leaf or brush list shows up as a different result.
//  3. The same 1,000 traces (curves included) hashed and compared with the
//     reviewed digests in tests/golden/collision-traces.txt, so any later
//     change to collision results is caught. Regenerate them deliberately with
//     FAKK2_UPDATE_GOLDEN=1 (TEST_RUNNER_FAKK2_UPDATE_GOLDEN=1 under xcodebuild).

#import "EngineSupport.h"
#import "TestSupport.h"

#include "fakk/bsp.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <vector>

using enginetest::FilesystemUp;
using enginetest::MakeTempDirectory;

namespace {

constexpr int   kTracesPerMap = 1000;
constexpr float kClipEpsilon  = 0.125f; // SURFACE_CLIP_EPSILON in cm_local.h

// Deterministic on every platform (std distributions are not).
struct Rng {
    uint32_t state;
    explicit Rng(uint32_t seed) : state(seed ? seed : 1) {}
    uint32_t next()
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }
    float unit() { return static_cast<float>(next() >> 8) * (1.0f / 16777216.0f); }
    float range(float lo, float hi) { return lo + (hi - lo) * unit(); }
};

struct TraceCase {
    float start[3], end[3], mins[3], maxs[3];
};

struct Result {
    bool    allsolid = false, startsolid = false;
    float   fraction = 1;
    float   normal[3] = {0, 0, 0};
    int     contents = 0;
    // Contents of every brush entered at the winning fraction. Overlapping
    // brushes tie, and which one a trace reports depends on visiting order.
    std::vector<int> tied;
};

uint32_t SeedFor(const std::string &name)
{
    uint32_t h = 2166136261u;
    for (char c : name) {
        h = (h ^ static_cast<uint8_t>(c)) * 16777619u;
    }
    return h;
}

std::vector<TraceCase> MakeCases(const fakk::BspModel &world, const std::string &name)
{
    Rng                    rng(SeedFor(name));
    std::vector<TraceCase> cases;
    const float            boxes[4][6] = {
        {0, 0, 0, 0, 0, 0},           // point
        {-8, -8, -8, 8, 8, 8},        // small cube
        {-16, -16, 0, 16, 16, 72},    // character-sized, off-centre
        {-4, -12, -24, 20, 12, 8},    // asymmetric on every axis
    };
    for (int i = 0; i < kTracesPerMap; ++i) {
        TraceCase c{};
        for (int k = 0; k < 3; ++k) {
            c.start[k] = rng.range(world.mins[k], world.maxs[k]);
            c.end[k]   = rng.range(world.mins[k], world.maxs[k]);
        }
        if (i % 5 == 4) { // straight down, the commonest game trace
            c.end[0] = c.start[0];
            c.end[1] = c.start[1];
            c.end[2] = c.start[2] - 2048;
        }
        if (i % 50 == 49) { // position test
            for (int k = 0; k < 3; ++k) {
                c.end[k] = c.start[k];
            }
        }
        const float *b = boxes[i % 4];
        for (int k = 0; k < 3; ++k) {
            c.mins[k] = b[k];
            c.maxs[k] = b[k + 3];
        }
        cases.push_back(c);
    }
    return cases;
}

Result EngineTrace(const TraceCase &c, int mask)
{
    trace_t t;
    CM_BoxTrace(&t, c.start, c.end, c.mins, c.maxs, 0, mask, 0);
    Result r;
    r.allsolid   = t.allsolid;
    r.startsolid = t.startsolid;
    r.fraction   = t.fraction;
    r.contents   = t.contents;
    if (t.fraction < 1 && !t.allsolid) {
        VectorCopy(t.plane.normal, r.normal);
    }
    return r;
}

// ---------------------------------------------------------------------------
// Brute-force reference: every brush of the world model, no tree.

float Dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

Result ReferenceTrace(const fakk::BspMap &map, const TraceCase &c, int mask)
{
    float size[2][3], start[3], end[3];
    for (int k = 0; k < 3; ++k) {
        const float offset = (c.mins[k] + c.maxs[k]) * 0.5f;
        size[0][k]         = c.mins[k] - offset;
        size[1][k]         = c.maxs[k] - offset;
        start[k]           = c.start[k] + offset;
        end[k]             = c.end[k] + offset;
    }
    const bool position = c.start[0] == c.end[0] && c.start[1] == c.end[1] && c.start[2] == c.end[2];

    Result                 out;
    const fakk::BspModel  &world = map.models[0];
    for (int32_t b = world.firstBrush; b < world.firstBrush + world.numBrushes; ++b) {
        const fakk::BspBrush &brush    = map.brushes[static_cast<size_t>(b)];
        const int             contents = map.shaders[static_cast<size_t>(brush.shaderNum)].contentFlags;
        if (!(contents & mask) || brush.numSides == 0) {
            continue;
        }
        float enterFrac = -1, leaveFrac = 1;
        bool  startout = false, getout = false, outside = false;
        const float *clip = nullptr;
        for (int32_t s = 0; s < brush.numSides; ++s) {
            const fakk::BspPlane &plane = map.planes[static_cast<size_t>(
                map.brushSides[static_cast<size_t>(brush.firstSide + s)].planeNum)];
            float corner[3];
            for (int k = 0; k < 3; ++k) {
                corner[k] = plane.normal[k] < 0 ? size[1][k] : size[0][k];
            }
            const float dist = plane.dist - Dot(corner, plane.normal);
            const float d1   = Dot(start, plane.normal) - dist;
            if (position) {
                if (d1 > 0) {
                    outside = true;
                    break;
                }
                continue;
            }
            const float d2 = Dot(end, plane.normal) - dist;
            if (d1 <= 0 && d2 <= 0) {
                continue;
            }
            if (d2 > 0) {
                getout = true;
            }
            if (d1 > 0) {
                startout = true;
                if (d2 >= kClipEpsilon || d2 >= d1) {
                    outside = true;
                    break;
                }
            }
            if (d1 > d2) {
                float f = (d1 - kClipEpsilon) / (d1 - d2);
                f       = f < 0 ? 0 : f;
                if (f > enterFrac) {
                    enterFrac = f;
                    clip      = plane.normal;
                }
            } else {
                float f = (d1 + kClipEpsilon) / (d1 - d2);
                f       = f > 1 ? 1 : f;
                leaveFrac = f < leaveFrac ? f : leaveFrac;
            }
        }
        if (outside) {
            continue;
        }
        if (position) {
            out.startsolid = out.allsolid = true;
            out.fraction                  = 0;
            out.contents |= contents;
            continue;
        }
        if (!startout) {
            out.startsolid = true;
            if (!getout) {
                out.allsolid = true;
                out.fraction = 0;
            }
            continue;
        }
        if (enterFrac <= leaveFrac && enterFrac > -1 && clip) {
            const float f = enterFrac < 0 ? 0 : enterFrac;
            if (f < out.fraction) {
                out.tied.clear();
                out.fraction = f;
                out.contents = contents;
                for (int k = 0; k < 3; ++k) {
                    out.normal[k] = clip[k];
                }
            }
            if (f == out.fraction) {
                out.tied.push_back(contents);
            }
        }
    }
    if (out.allsolid) {
        out.normal[0] = out.normal[1] = out.normal[2] = 0;
    }
    return out;
}

// ---------------------------------------------------------------------------

uint64_t Fnv(uint64_t h, const void *data, size_t size)
{
    const auto *p = static_cast<const uint8_t *>(data);
    for (size_t i = 0; i < size; ++i) {
        h = (h ^ p[i]) * 1099511628211ull;
    }
    return h;
}

uint64_t HashResult(uint64_t h, const trace_t &t)
{
    const int32_t flags[4] = {t.allsolid, t.startsolid, t.contents, t.surfaceFlags};
    h                      = Fnv(h, flags, sizeof(flags));
    h                      = Fnv(h, &t.fraction, sizeof(t.fraction));
    h                      = Fnv(h, t.endpos, sizeof(t.endpos));
    if (t.fraction < 1 && !t.allsolid) {
        h = Fnv(h, t.plane.normal, sizeof(t.plane.normal));
    }
    return h;
}

std::map<std::string, std::string> ReadGolden(const std::string &path)
{
    std::map<std::string, std::string> rows;
    std::ifstream                      in(path);
    std::string                        line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        const size_t space = line.find(' ');
        rows[line.substr(0, space)] = line;
    }
    return rows;
}

std::vector<std::string> ExampleMapNames(const std::string &directory)
{
    std::vector<std::string> names;
    for (NSString *file in [[NSFileManager.defaultManager contentsOfDirectoryAtPath:@(directory.c_str()) error:nil]
             sortedArrayUsingSelector:@selector(compare:)]) {
        if ([file.pathExtension.lowercaseString isEqualToString:@"bsp"]) {
            names.push_back(file.stringByDeletingPathExtension.UTF8String);
        }
    }
    return names;
}

} // namespace

@interface CollisionTests : XCTestCase
@end

@implementation CollisionTests

// Copies the example maps into <write path>/fakk/maps/example, where the
// engine's search path finds them ahead of the retail paks.
- (bool)mountExamples:(const std::string &)examples retail:(const std::string &)retail
{
    const std::string writePath = MakeTempDirectory("t22");
    NSString         *target    = @((writePath + "/" BASEGAME "/maps/example").c_str());
    [NSFileManager.defaultManager createDirectoryAtPath:target withIntermediateDirectories:YES attributes:nil error:nil];
    for (const std::string &name : ExampleMapNames(examples)) {
        NSString *from = @((examples + "/" + name + ".bsp").c_str());
        NSString *to   = [target stringByAppendingPathComponent:@((name + ".bsp").c_str())];
        [NSFileManager.defaultManager copyItemAtPath:from toPath:to error:nil];
    }
    return FilesystemUp(retail, writePath);
}

- (void)loadMap:(const std::string &)qpath
{
    int checksum = 0;
    CM_LoadMap(qpath.c_str(), qfalse, &checksum);
    Cvar_Set2("cm_noCurves", "0", qtrue);
}

- (void)testLetterboxTracesMatchTheMapSource
{
    FAKK_REQUIRE_RETAIL_DATA(retail);
    FAKK_REQUIRE_EXAMPLE_MAPS(examples);
    XCTAssertTrue([self mountExamples:examples retail:retail]);
    [self loadMap:"maps/example/letterbox.bsp"];

    // letterbox.map: floor brush top z = 0, ceiling z = 256, walls x, y = +-256.
    const vec3_t origin = {0, 0, 0}, player[2] = {{-16, -16, 0}, {16, 16, 72}};
    trace_t      t;
    vec3_t       a = {0, 0, 128}, b = {0, 0, -100};

    CM_BoxTrace(&t, a, b, origin, origin, 0, CONTENTS_SOLID, 0);
    XCTAssertEqualWithAccuracy(t.endpos[2], 0.125f, 1e-4f);
    XCTAssertEqualWithAccuracy(t.plane.normal[2], 1.0f, 1e-6f);
    XCTAssertEqual(t.contents & CONTENTS_SOLID, CONTENTS_SOLID);

    b[2] = 400;
    CM_BoxTrace(&t, a, b, origin, origin, 0, CONTENTS_SOLID, 0);
    XCTAssertEqualWithAccuracy(t.endpos[2], 255.875f, 1e-4f);
    XCTAssertEqualWithAccuracy(t.plane.normal[2], -1.0f, 1e-6f);

    a[2] = 100;
    b[2] = -100;
    CM_BoxTrace(&t, a, b, player[0], player[1], 0, CONTENTS_SOLID, 0);
    XCTAssertEqualWithAccuracy(t.endpos[2], 0.125f, 1e-4f); // the box's mins.z rests on the floor

    vec3_t c = {0, 0, 128}, d = {400, 0, 128};
    CM_BoxTrace(&t, c, d, player[0], player[1], 0, CONTENTS_SOLID, 0);
    XCTAssertEqualWithAccuracy(t.endpos[0], 256.0f - 16.0f - 0.125f, 1e-3f);
    XCTAssertEqualWithAccuracy(t.plane.normal[0], -1.0f, 1e-6f);

    const vec3_t inFloor = {0, 0, -4}, inRoom = {0, 0, 128}, outside = {0, 0, 600};
    XCTAssertEqual(CM_PointContents(inFloor, 0) & CONTENTS_SOLID, CONTENTS_SOLID);
    XCTAssertEqual(CM_PointContents(inRoom, 0), 0);
    XCTAssertEqual(CM_NumInlineModels() >= 1, true);
    (void)outside;
}

- (void)testSeededTracesMatchBruteForceAndStoredDigests
{
    FAKK_REQUIRE_RETAIL_DATA(retail);
    FAKK_REQUIRE_EXAMPLE_MAPS(examples);
    XCTAssertTrue([self mountExamples:examples retail:retail]);

    const std::string goldenPath = fakktest::ProjectPath("tests/golden/collision-traces.txt");
    const auto        golden     = ReadGolden(goldenPath);
    const bool        update     = std::getenv("FAKK2_UPDATE_GOLDEN") != nullptr;
    std::ostringstream fresh;
    fresh << "# Open-F.A.K.K.2 collision golden digests (test T2.2, CollisionTests.mm).\n"
             "# Per example map: FNV-1a of 1,000 seeded CM_BoxTrace results (fraction, endpos, plane,\n"
             "# contents, flags), curves included. Reviewed against the brute-force brush tracer and\n"
             "# the hand-checked letterbox traces before being committed.\n";

    const std::vector<std::string> names = ExampleMapNames(examples);
    XCTAssertEqual(names.size(), 32u);
    const int mask = CONTENTS_SOLID | CONTENTS_PLAYERCLIP;

    for (const std::string &name : names) {
        std::string               fileError;
        std::string               bytes;
        XCTAssertTrue(enginetest::ReadDiskFile(examples + "/" + name + ".bsp", &bytes));
        fakk::BspMap map;
        XCTAssertTrue(fakk::LoadBsp(reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size(), map, &fileError),
                      @"%s: %s", name.c_str(), fileError.c_str());
        [self loadMap:"maps/example/" + name + ".bsp"];

        // The engine and engine/formats agree on the map's shape.
        XCTAssertEqual(CM_NumInlineModels(), static_cast<int>(map.models.size()), @"%s", name.c_str());
        XCTAssertEqual(CM_NumClusters(), map.visibility.numClusters, @"%s", name.c_str());

        const auto cases = MakeCases(map.models[0], name);

        // Digest with curves on.
        uint64_t digest = 1469598103934665603ull;
        int      hits = 0, solid = 0;
        for (const TraceCase &c : cases) {
            trace_t t;
            CM_BoxTrace(&t, c.start, c.end, c.mins, c.maxs, 0, mask, 0);
            digest = HashResult(digest, t);
            hits += t.fraction < 1;
            solid += t.startsolid;
        }
        char row[256];
        std::snprintf(row, sizeof(row), "%s %016llx hits=%d startsolid=%d", name.c_str(),
                      static_cast<unsigned long long>(digest), hits, solid);
        fresh << row << "\n";
        if (!update) {
            auto it = golden.find(name);
            XCTAssertTrue(it != golden.end(), @"no golden digest for %s; computed: %s", name.c_str(), row);
            if (it != golden.end()) {
                XCTAssertEqual(it->second, std::string(row), @"%s", name.c_str());
            }
        }

        // Brute force, brushes only.
        Cvar_Set2("cm_noCurves", "1", qtrue);
        int mismatches = 0;
        for (size_t i = 0; i < cases.size(); ++i) {
            const Result e = EngineTrace(cases[i], mask);
            const Result r = ReferenceTrace(map, cases[i], mask);
            bool same = e.allsolid == r.allsolid && e.startsolid == r.startsolid
                     && std::fabs(e.fraction - r.fraction) <= 1e-5f;
            // Contents name the brush hit; with the start in solid it is
            // whichever solid brush was visited last, so only a clean hit is compared.
            if (same && !e.startsolid && e.fraction < 1) {
                same = std::find(r.tied.begin(), r.tied.end(), e.contents) != r.tied.end();
            }
            for (int k = 0; k < 3 && same; ++k) {
                same = std::fabs(e.normal[k] - r.normal[k]) <= 1e-6f;
            }
            if (!same && mismatches++ < 5) {
                XCTFail(@"%s trace %zu: engine frac %.6f solid %d/%d contents %x n(%g %g %g), brute force frac %.6f "
                        @"solid %d/%d contents %x n(%g %g %g)",
                        name.c_str(), i, e.fraction, e.startsolid, e.allsolid, e.contents, e.normal[0], e.normal[1],
                        e.normal[2], r.fraction, r.startsolid, r.allsolid, r.contents, r.normal[0], r.normal[1],
                        r.normal[2]);
            }
        }
        XCTAssertEqual(mismatches, 0, @"%s", name.c_str());

        // Point contents agree at the start of every trace.
        for (const TraceCase &c : cases) {
            TraceCase p = c;
            for (int k = 0; k < 3; ++k) {
                p.end[k] = p.start[k];
                p.mins[k] = p.maxs[k] = 0;
            }
            const int engine    = CM_PointContents(p.start, 0) & mask;
            const int reference = ReferenceTrace(map, p, mask).contents & mask;
            XCTAssertEqual(engine, reference, @"%s at (%g %g %g)", name.c_str(), p.start[0], p.start[1], p.start[2]);
        }
        Cvar_Set2("cm_noCurves", "0", qtrue);
    }

    if (update) {
        std::ofstream out(goldenPath, std::ios::trunc);
        out << fresh.str();
        NSLog(@"wrote %s", goldenPath.c_str());
    }
}

- (void)testEveryRetailMapLoadsIntoTheClipModel
{
    FAKK_REQUIRE_RETAIL_DATA(retail);
    XCTAssertTrue(FilesystemUp(retail, MakeTempDirectory("t22r")));
    int    count = 0;
    char **list  = nullptr;
    int    n     = 0;
    list         = FS_ListFiles("maps", ".bsp", qfalse, &n);
    for (int i = 0; i < n; ++i) {
        const std::string qpath = std::string("maps/") + list[i];
        [self loadMap:qpath];
        XCTAssertGreaterThan(CM_NumInlineModels(), 0, @"%s", qpath.c_str());
        XCTAssertGreaterThan(CM_NumClusters(), 0, @"%s", qpath.c_str());
        ++count;
    }
    FS_FreeFileList(list);
    XCTAssertEqual(count, 49);
}

@end
