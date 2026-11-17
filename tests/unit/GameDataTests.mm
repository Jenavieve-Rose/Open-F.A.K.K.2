// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - tests for locating and summarising a data folder. (Suite T0)
// Built from synthetic archives, so they run without retail data.

#import "TestSupport.h"

#include "fakk/gamedata.h"

using fakktest::BuildZip;
using fakktest::Bytes;
using fakktest::ZipItem;

@interface GameDataTests : XCTestCase
@end

@implementation GameDataTests {
    NSString *_dir;
}

- (void)setUp
{
    _dir = [NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    [NSFileManager.defaultManager createDirectoryAtPath:_dir withIntermediateDirectories:YES attributes:nil error:nil];
}

- (void)tearDown
{
    [NSFileManager.defaultManager removeItemAtPath:_dir error:nil];
}

- (void)writeArchive:(NSString *)name items:(const std::vector<ZipItem> &)items
{
    const std::vector<uint8_t> zip = BuildZip(items);
    [[NSData dataWithBytes:zip.data() length:zip.size()] writeToFile:[_dir stringByAppendingPathComponent:name]
                                                          atomically:YES];
}

- (std::string)directory
{
    return _dir.fileSystemRepresentation;
}

- (void)testCountsFilesAndExtensionsAcrossArchivesIgnoringDirectories
{
    [self writeArchive:@"pak0.pk3"
                 items:{{"maps/a.bsp", Bytes("x")}, {"maps/", {}}, {"textures/b.ftx", Bytes("y")}}];
    [self writeArchive:@"pak1.pk3" items:{{"maps/c.BSP", Bytes("z"), true}, {"README", Bytes("r")}}];

    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData([self directory], data, &error), @"%s", error.c_str());
    XCTAssertEqual(data.paks.size(), 2u);
    XCTAssertEqual(data.fileCount(), 4u);

    const auto census = data.census();
    XCTAssertEqual(census.at("bsp"), 2u);
    XCTAssertEqual(census.at("ftx"), 1u);
    XCTAssertEqual(census.at(""), 1u);
    XCTAssertEqual(census.count("/"), 0u);
}

- (void)testArchivesOpenInCaseFoldedNameOrderSoLaterOnesWin
{
    // Created out of order and with mixed case: PAK1 must still load after pak0.
    [self writeArchive:@"PAK1.PK3" items:{{"scripts/s.txt", Bytes("new")}}];
    [self writeArchive:@"pak0.pk3" items:{{"scripts/s.txt", Bytes("old")}}];

    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData([self directory], data, &error), @"%s", error.c_str());
    const fakk::PakFile  *owner = nullptr;
    const fakk::PakEntry *entry = data.find("Scripts\\S.TXT", &owner);
    XCTAssertTrue(entry != nullptr);
    XCTAssertTrue(owner != nullptr && [@(owner->path().c_str()) hasSuffix:@"PAK1.PK3"]);
    XCTAssertTrue(data.find("missing.txt") == nullptr);
}

- (void)testIgnoresFilesThatAreNotArchives
{
    [self writeArchive:@"pak0.pk3" items:{{"a.txt", Bytes("a")}}];
    [@"notes" writeToFile:[_dir stringByAppendingPathComponent:@"readme.pk"] atomically:YES encoding:NSUTF8StringEncoding error:nil];

    fakk::GameData data;
    XCTAssertTrue(fakk::OpenGameData([self directory], data, nullptr));
    XCTAssertEqual(data.paks.size(), 1u);
}

- (void)testFailsWithoutArchivesOrWithAnUnreadableOne
{
    fakk::GameData data;
    std::string    error;
    XCTAssertFalse(fakk::LooksLikeGameDirectory([self directory]));
    XCTAssertFalse(fakk::OpenGameData([self directory], data, &error));
    XCTAssertTrue(error.find("no .pk3") != std::string::npos);

    XCTAssertFalse(fakk::OpenGameData([self directory] + "/does-not-exist", data, &error));
    XCTAssertTrue(error.find("cannot open") != std::string::npos);

    [self writeArchive:@"pak0.pk3" items:{{"a.txt", Bytes("a")}}];
    [@"not a zip" writeToFile:[_dir stringByAppendingPathComponent:@"pak1.pk3"] atomically:YES encoding:NSUTF8StringEncoding error:nil];
    XCTAssertTrue(fakk::LooksLikeGameDirectory([self directory]));
    XCTAssertFalse(fakk::OpenGameData([self directory], data, &error));
    XCTAssertTrue(data.paks.empty(), @"a failed open must not leave archives behind");
}

@end
