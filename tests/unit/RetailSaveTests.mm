// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - the retail save-game oracle. (Suite T0, test T0.9)
//
// Save games written by the retail game record, object by object, the level
// state Ritual's game code produced under the real engine. These tests check
// that every save slot in <fakk>/save walks cleanly and that it matches the
// manifest committed in tests/oracle/retail-saves.txt. Later phases load the
// same slots into the ported game code and compare against that manifest.
//
// Skipped without retail data. A slot whose file sizes differ from the
// manifest belongs to another installation and is not compared.

#import "TestSupport.h"

#include "fakk/gamedata.h"
#include "fakk/save.h"

#include <map>
#include <set>
#include <sstream>

namespace {

std::string ManifestPath()
{
    NSString *source = @__FILE__; // tests/unit/RetailSaveTests.mm
    NSString *tests  = source.stringByDeletingLastPathComponent.stringByDeletingLastPathComponent;
    return [tests stringByAppendingPathComponent:@"oracle/retail-saves.txt"].fileSystemRepresentation;
}

// Slot base name -> its block of manifest text, including the [slot] line.
std::map<std::string, std::string> ReadManifest()
{
    std::map<std::string, std::string> blocks;
    NSString *text = [NSString stringWithContentsOfFile:@(ManifestPath().c_str()) encoding:NSUTF8StringEncoding error:nil];
    std::istringstream in(text ? text.UTF8String : "");
    std::string        line, current;
    while (std::getline(in, line)) {
        if (line.rfind("[slot ", 0) == 0) {
            current = line.substr(6, line.size() - 7);
        }
        if (!current.empty() && !line.empty()) {
            blocks[current] += line + "\n";
        }
    }
    return blocks;
}

std::string BytesLine(const std::string &block)
{
    const size_t start = block.find("\nbytes ");
    return start == std::string::npos ? std::string() : block.substr(start + 1, block.find('\n', start + 1) - start - 1);
}

} // namespace

@interface RetailSaveTests : XCTestCase
@end

@implementation RetailSaveTests

- (std::string)saveDirectoryOrSkip:(std::string &)fakkDirectory
{
    fakkDirectory = fakktest::RetailDataDirectory();
    const std::string saves = fakkDirectory + "/save";
    if (fakkDirectory.empty() || fakk::ListSaveSlots(saves).empty()) {
        return std::string();
    }
    return saves;
}

- (void)testEverySaveSlotWalksCleanly
{
    std::string       fakk;
    const std::string saves = [self saveDirectoryOrSkip:fakk];
    if (saves.empty()) {
        XCTSkip(@"No retail save games found.");
    }
    for (const std::string &base : fakk::ListSaveSlots(saves)) {
        fakk::SaveSlot slot;
        std::string    error;
        XCTAssertTrue(fakk::OpenSaveSlot(saves, base, slot, &error), @"%s", error.c_str());
        XCTAssertEqual(slot.level.gameApiVersion, 4);
        XCTAssertGreaterThan(slot.level.entities.size(), 1u, @"%s has no entities", base.c_str());
        XCTAssertEqual(slot.level.entities[1].className, std::string("Player"), @"%s", base.c_str());
        XCTAssertEqual(slot.level.entities[1].entityNumber, 0, @"%s", base.c_str());
    }
}

- (void)testEverySaveNamesAMapInTheGameData
{
    std::string       fakk;
    const std::string saves = [self saveDirectoryOrSkip:fakk];
    if (saves.empty()) {
        XCTSkip(@"No retail save games found.");
    }
    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData(fakk, data, &error), @"%s", error.c_str());
    for (const std::string &base : fakk::ListSaveSlots(saves)) {
        fakk::SaveSlot slot;
        if (!fakk::OpenSaveSlot(saves, base, slot, &error)) {
            continue; // reported by testEverySaveSlotWalksCleanly
        }
        const std::string map = "maps/" + slot.server.mapName + ".bsp";
        XCTAssertTrue(data.find(map) != nullptr, @"%s names %s, which is not in the paks", base.c_str(), map.c_str());
    }
}

- (void)testSaveSlotsMatchTheCommittedOracleManifest
{
    std::string       fakk;
    const std::string saves = [self saveDirectoryOrSkip:fakk];
    if (saves.empty()) {
        XCTSkip(@"No retail save games found.");
    }
    const auto manifest = ReadManifest();
    XCTAssertFalse(manifest.empty(), @"manifest missing: %s", ManifestPath().c_str());

    size_t compared = 0;
    for (const std::string &base : fakk::ListSaveSlots(saves)) {
        const auto expected = manifest.find(base);
        if (expected == manifest.end()) {
            continue;
        }
        fakk::SaveSlot slot;
        std::string    error;
        if (!fakk::OpenSaveSlot(saves, base, slot, &error)) {
            continue;
        }
        const std::string actual = fakk::DescribeSaveSlot(slot);
        if (BytesLine(actual) != BytesLine(expected->second)) {
            continue; // a different save in the same slot
        }
        ++compared;
        if (actual != expected->second) {
            std::istringstream a(actual), e(expected->second);
            std::string        lineA, lineE;
            int                number = 0;
            while (std::getline(a, lineA) && std::getline(e, lineE) && lineA == lineE) {
                ++number;
            }
            XCTFail(@"%s differs from tests/oracle/retail-saves.txt at line %d of its block: found \"%s\", "
                    @"expected \"%s\"", base.c_str(), number + 1, lineA.c_str(), lineE.c_str());
        }
    }
    if (compared == 0) {
        XCTSkip(@"None of this machine's save slots match the committed manifest.");
    }
}

@end
