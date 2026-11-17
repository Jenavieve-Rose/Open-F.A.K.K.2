// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - tests that run against the retail game data. (Suite T0)
//
// These are skipped, not failed, on a machine without the data. Set
// FAKK2_DATA_DIR (TEST_RUNNER_FAKK2_DATA_DIR under xcodebuild) to point at a
// "fakk" folder elsewhere.

#import "TestSupport.h"

#include "fakk/bsp.h"
#include "fakk/ftx.h"
#include "fakk/gamedata.h"

#include <set>

@interface RetailDataTests : XCTestCase
@end

@implementation RetailDataTests

- (fakk::GameData)openData:(const std::string &)directory
{
    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData(directory, data, &error), @"%s", error.c_str());
    return data;
}

- (void)testRetailPak0HoldsTheThirtyCampaignMaps
{
    FAKK_REQUIRE_RETAIL_DATA(directory);
    std::string error;
    auto        pak0 = fakk::PakFile::Open(directory + "/pak0.pk3", &error);
    XCTAssertTrue(pak0 != nullptr, @"%s", error.c_str());

    std::set<std::string> maps;
    for (const fakk::PakEntry &entry : pak0->entries()) {
        if (entry.extension() == "bsp") {
            maps.insert(entry.key);
        }
    }
    XCTAssertEqual(maps.size(), 30u);
    for (const char *name : {"maps/intro.bsp", "maps/training.bsp", "maps/homes1.bsp", "maps/towncenter_good.bsp",
                             "maps/swamp1.bsp", "maps/cliff1.bsp", "maps/oracle.bsp", "maps/gruff.bsp", "maps/end.bsp"}) {
        XCTAssertTrue(maps.count(name) == 1, @"missing %s", name);
    }
}

- (void)testEveryMapHasAValidFakkV12Header
{
    FAKK_REQUIRE_RETAIL_DATA(directory);
    fakk::GameData data  = [self openData:directory];
    size_t         count = 0;

    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &entry : pak->entries()) {
            if (entry.extension() != "bsp") {
                continue;
            }
            std::vector<uint8_t> head;
            std::string          error;
            fakk::BspHeader      header;
            XCTAssertTrue(pak->readPrefix(entry, fakk::kBspHeaderSize, head, &error), @"%s: %s", entry.name.c_str(), error.c_str());
            XCTAssertTrue(fakk::ParseBspHeader(head.data(), head.size(), header, &error), @"%s: %s", entry.name.c_str(), error.c_str());
            XCTAssertTrue(fakk::ValidateBspLumps(header, entry.uncompressedSize, &error), @"%s: %s", entry.name.c_str(), error.c_str());
            XCTAssertGreaterThan(header.lumps[fakk::kLumpEntities].length, 0u, @"%s", entry.name.c_str());
            XCTAssertGreaterThan(header.lumps[fakk::kLumpModels].length, 0u, @"%s", entry.name.c_str());
            ++count;
        }
    }
    XCTAssertGreaterThanOrEqual(count, 30u);
}

- (void)testEveryTextureHasAValidHeader
{
    FAKK_REQUIRE_RETAIL_DATA(directory);
    fakk::GameData data  = [self openData:directory];
    size_t         count = 0;

    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &entry : pak->entries()) {
            if (entry.extension() != "ftx") {
                continue;
            }
            std::vector<uint8_t> head;
            std::string          error;
            fakk::FtxHeader      header;
            XCTAssertTrue(pak->readPrefix(entry, fakk::kFtxHeaderSize, head, &error), @"%s: %s", entry.name.c_str(), error.c_str());
            XCTAssertTrue(fakk::ParseFtxHeader(head.data(), head.size(), header, &error), @"%s: %s", entry.name.c_str(), error.c_str());
            XCTAssertTrue(fakk::ValidateFtxSize(header, entry.uncompressedSize, &error), @"%s: %s", entry.name.c_str(), error.c_str());
            ++count;
        }
    }
    XCTAssertGreaterThanOrEqual(count, 2709u); // retail pak0 alone holds 2,709
}

// Full decompression with CRC verification of every text asset the game
// modules parse themselves. Exercises inflate on a few hundred real entries.
- (void)testScriptAndShaderFilesDecompressWithValidCrc
{
    FAKK_REQUIRE_RETAIL_DATA(directory);
    fakk::GameData              data = [self openData:directory];
    const std::set<std::string> wanted = {"scr", "shader", "st", "urc", "mus", "cfg"};
    size_t                      count  = 0;

    for (const auto &pak : data.paks) {
        for (const fakk::PakEntry &entry : pak->entries()) {
            if (entry.isDirectory() || wanted.count(entry.extension()) == 0) {
                continue;
            }
            std::vector<uint8_t> body;
            std::string          error;
            XCTAssertTrue(pak->read(entry, body, &error), @"%s", error.c_str());
            XCTAssertEqual(body.size(), static_cast<size_t>(entry.uncompressedSize));
            ++count;
        }
    }
    XCTAssertGreaterThan(count, 200u);
}

- (void)testLaterArchiveOverridesEarlierOne
{
    FAKK_REQUIRE_RETAIL_DATA(directory);
    fakk::GameData data = [self openData:directory];
    if (data.paks.size() < 2) {
        XCTSkip(@"Only one archive present; nothing can be overridden.");
    }

    // Find any file that pak0 and a later archive both carry.
    const fakk::PakFile *first = data.paks.front().get();
    for (const fakk::PakEntry &entry : first->entries()) {
        if (entry.isDirectory()) {
            continue;
        }
        const fakk::PakFile  *owner = nullptr;
        const fakk::PakEntry *found = data.find(entry.key, &owner);
        XCTAssertTrue(found != nullptr);
        if (owner != first) {
            // The lookup must return the copy from the last archive that has it.
            for (auto it = data.paks.rbegin(); it != data.paks.rend(); ++it) {
                if ((*it)->find(entry.key)) {
                    XCTAssertTrue(it->get() == owner, @"%s", entry.name.c_str());
                    break;
                }
            }
            return;
        }
    }
    XCTSkip(@"No file is present in more than one archive.");
}

@end
