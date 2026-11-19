// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - tests for locating and summarising a data folder. (Suite T0)
// Built from synthetic archives, so they run without retail data.

#include "TestSupport.h"

#include "fakk/gamedata.h"

using fakktest::BuildZip;
using fakktest::Bytes;
using fakktest::ZipItem;

namespace {

std::string g_dir; // a fresh folder per test

void WriteArchive(const char *name, const std::vector<ZipItem> &items)
{
    fakktest::WriteBytes(g_dir + "/" + name, BuildZip(items));
}

} // namespace

FAKK_SETUP(GameDataTests)
{
    if (!g_dir.empty()) {
        fakktest::RemoveTree(g_dir);
    }
    g_dir = fakktest::MakeTempDirectory("gamedata");
}

FAKK_TEST(GameDataTests, testCountsFilesAndExtensionsAcrossArchivesIgnoringDirectories)
{
    WriteArchive("pak0.pk3", {{"maps/a.bsp", Bytes("x")}, {"maps/", {}}, {"textures/b.ftx", Bytes("y")}});
    WriteArchive("pak1.pk3", {{"maps/c.BSP", Bytes("z"), true}, {"README", Bytes("r")}});

    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData(g_dir, data, &error), "%s", error.c_str());
    XCTAssertEqual(data.paks.size(), 2u);
    XCTAssertEqual(data.fileCount(), 4u);

    const auto census = data.census();
    XCTAssertEqual(census.at("bsp"), 2u);
    XCTAssertEqual(census.at("ftx"), 1u);
    XCTAssertEqual(census.at(""), 1u);
    XCTAssertEqual(census.count("/"), 0u);
}

FAKK_TEST(GameDataTests, testArchivesOpenInCaseFoldedNameOrderSoLaterOnesWin)
{
    // Created out of order and with mixed case: PAK1 must still load after pak0.
    WriteArchive("PAK1.PK3", {{"scripts/s.txt", Bytes("new")}});
    WriteArchive("pak0.pk3", {{"scripts/s.txt", Bytes("old")}});

    fakk::GameData data;
    std::string    error;
    XCTAssertTrue(fakk::OpenGameData(g_dir, data, &error), "%s", error.c_str());
    const fakk::PakFile  *owner = nullptr;
    const fakk::PakEntry *entry = data.find("Scripts\\S.TXT", &owner);
    XCTAssertTrue(entry != nullptr);
    XCTAssertTrue(owner != nullptr && owner->path().size() >= 8 && owner->path().compare(owner->path().size() - 8, 8, "PAK1.PK3") == 0);
    XCTAssertTrue(data.find("missing.txt") == nullptr);
}

FAKK_TEST(GameDataTests, testIgnoresFilesThatAreNotArchives)
{
    WriteArchive("pak0.pk3", {{"a.txt", Bytes("a")}});
    fakktest::WriteBytes(g_dir + "/readme.pk", Bytes("notes"));

    fakk::GameData data;
    XCTAssertTrue(fakk::OpenGameData(g_dir, data, nullptr));
    XCTAssertEqual(data.paks.size(), 1u);
}

FAKK_TEST(GameDataTests, testFailsWithoutArchivesOrWithAnUnreadableOne)
{
    fakk::GameData data;
    std::string    error;
    XCTAssertFalse(fakk::LooksLikeGameDirectory(g_dir));
    XCTAssertFalse(fakk::OpenGameData(g_dir, data, &error));
    XCTAssertTrue(error.find("no .pk3") != std::string::npos);

    XCTAssertFalse(fakk::OpenGameData(g_dir + "/does-not-exist", data, &error));
    XCTAssertTrue(error.find("cannot open") != std::string::npos);

    WriteArchive("pak0.pk3", {{"a.txt", Bytes("a")}});
    fakktest::WriteBytes(g_dir + "/pak1.pk3", Bytes("not a zip"));
    XCTAssertTrue(fakk::LooksLikeGameDirectory(g_dir));
    XCTAssertFalse(fakk::OpenGameData(g_dir, data, &error));
    XCTAssertTrue(data.paks.empty(), "a failed open must not leave archives behind");
}

