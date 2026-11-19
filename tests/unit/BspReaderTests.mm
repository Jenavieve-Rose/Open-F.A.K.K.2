// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - full BSP v12 reader (chunk 2.1, test T2.1).

#import "TestSupport.h"

#include "fakk/bsp.h"
#include "fakk/gamedata.h"

#include <fstream>
#include <iterator>

namespace {

std::vector<uint8_t> ReadFile(const std::string &path)
{
    std::ifstream in(path, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

void PutI32At(std::vector<uint8_t> &bytes, size_t offset, int32_t value)
{
    for (int i = 0; i < 4; ++i) {
        bytes[offset + i] = static_cast<uint8_t>(static_cast<uint32_t>(value) >> (8 * i));
    }
}

uint32_t LumpOffset(const std::vector<uint8_t> &bytes, int lump)
{
    fakk::BspHeader header;
    fakk::ParseBspHeader(bytes.data(), bytes.size(), header, nullptr);
    return header.lumps[lump].offset;
}

} // namespace

@interface BspReaderTests : XCTestCase
@end

@implementation BspReaderTests

- (void)checkMap:(const fakk::BspMap &)map name:(const std::string &)name
{
    XCTAssertFalse(map.shaders.empty(), @"%s", name.c_str());
    XCTAssertFalse(map.planes.empty(), @"%s", name.c_str());
    XCTAssertFalse(map.nodes.empty(), @"%s", name.c_str());
    XCTAssertFalse(map.leafs.empty(), @"%s", name.c_str());
    XCTAssertFalse(map.models.empty(), @"%s", name.c_str());
    XCTAssertTrue(map.entities.find("worldspawn") != std::string::npos, @"%s", name.c_str());
    XCTAssertGreaterThan(map.numAreas(), 0, @"%s", name.c_str());
    XCTAssertGreaterThan(map.visibility.numClusters, 0, @"%s", name.c_str());
}

- (void)testEveryRetailMapLoadsWithAllIndexesInRange
{
    FAKK_REQUIRE_RETAIL_DATA(directory);
    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData(directory, data, &error), @"%s", error.c_str());
    size_t count = 0;
    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &entry : pak->entries()) {
            if (entry.extension() != "bsp") {
                continue;
            }
            std::vector<uint8_t> bytes;
            fakk::BspMap         map;
            XCTAssertTrue(pak->read(entry, bytes, &error), @"%s", error.c_str());
            XCTAssertTrue(fakk::LoadBsp(bytes.data(), bytes.size(), map, &error), @"%s: %s", entry.name.c_str(),
                          error.c_str());
            [self checkMap:map name:entry.name];
            ++count;
        }
    }
    XCTAssertEqual(count, 49u);
}

- (void)testEveryExampleMapLoadsWithAllIndexesInRange
{
    FAKK_REQUIRE_EXAMPLE_MAPS(directory);
    size_t count = 0;
    for (NSString *file in [NSFileManager.defaultManager contentsOfDirectoryAtPath:@(directory.c_str()) error:nil]) {
        if (![file.pathExtension.lowercaseString isEqualToString:@"bsp"]) {
            continue;
        }
        const std::string    path  = directory + "/" + file.UTF8String;
        std::vector<uint8_t> bytes = ReadFile(path);
        fakk::BspMap         map;
        std::string          error;
        XCTAssertTrue(fakk::LoadBsp(bytes.data(), bytes.size(), map, &error), @"%s: %s", path.c_str(), error.c_str());
        [self checkMap:map name:path];
        ++count;
    }
    XCTAssertEqual(count, 32u);
}

// Each corruption hits one cross-lump index of a real map and must be refused.
- (void)testCorruptIndexesAreRefused
{
    FAKK_REQUIRE_EXAMPLE_MAPS(directory);
    const std::vector<uint8_t> original = ReadFile(directory + "/letterbox.bsp");
    fakk::BspMap               map;
    std::string                error;
    XCTAssertTrue(fakk::LoadBsp(original.data(), original.size(), map, &error), @"%s", error.c_str());

    struct Corruption {
        const char *what;
        int         lump;
        size_t      fieldOffset; // within the first record
        int32_t     value;
        const char *expect;
    };
    const Corruption cases[] = {
        {"node plane", fakk::kLumpNodes, 0, 1 << 20, "plane out of range"},
        {"node child", fakk::kLumpNodes, 4, -(1 << 20), "child out of range"},
        {"leaf surfaces", fakk::kLumpLeafs, 32, 1 << 20, "out of range"},
        {"leaf cluster", fakk::kLumpLeafs, 0, 1 << 20, "cluster out of range"},
        {"brush sides", fakk::kLumpBrushes, 0, 1 << 20, "out of range"},
        {"brush side plane", fakk::kLumpBrushSides, 0, -5, "out of range"},
        {"surface shader", fakk::kLumpSurfaces, 0, 1 << 20, "shader out of range"},
        {"surface type", fakk::kLumpSurfaces, 8, 99, "unknown type"},
        {"surface verts", fakk::kLumpSurfaces, 12, 1 << 28, "out of range"},
        {"surface lightmap", fakk::kLumpSurfaces, 28, 1 << 20, "lightmap out of range"},
        {"draw index", fakk::kLumpDrawIndexes, 0, 1 << 20, "index points outside"},
        {"leaf brush", fakk::kLumpLeafBrushes, 0, 1 << 20, "leaf brush out of range"},
        {"model surfaces", fakk::kLumpModels, 24, 1 << 20, "out of range"},
        {"visibility", fakk::kLumpVisibility, 0, 1 << 20, "visibility header"},
        {"entity light leaf", fakk::kLumpEntLights, 28, 1 << 20, "leaf out of range"},
    };
    for (const Corruption &c : cases) {
        std::vector<uint8_t> bytes = original;
        PutI32At(bytes, LumpOffset(bytes, c.lump) + c.fieldOffset, c.value);
        fakk::BspMap corrupt;
        XCTAssertFalse(fakk::LoadBsp(bytes.data(), bytes.size(), corrupt, &error), @"%s accepted", c.what);
        XCTAssertTrue(error.find(c.expect) != std::string::npos, @"%s: %s", c.what, error.c_str());
    }

    // A count over its named limit is refused before any allocation.
    std::vector<uint8_t> big = original;
    PutI32At(big, 12 + fakk::kLumpShaders * 8 + 4, static_cast<int32_t>(76 * (fakk::kBspMaxShaders + 1)));
    fakk::BspMap tooMany;
    XCTAssertFalse(fakk::LoadBsp(big.data(), big.size(), tooMany, &error));

    // Truncation anywhere is refused.
    for (size_t cut : {size_t(0), size_t(100), original.size() / 2, original.size() - 1}) {
        fakk::BspMap truncated;
        XCTAssertFalse(fakk::LoadBsp(original.data(), cut, truncated, &error), @"accepted %zu bytes", cut);
    }
}

@end
